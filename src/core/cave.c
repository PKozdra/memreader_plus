#include <stdio.h>
#include <string.h>

#include "batch.h"

enum { CAVE_ROOM = 4096, NEAR_REACH = 0x70000000, MAX_PREPARED = 1024, HEADER_SIZE = 160 };
enum { BLOCK_SIZE = 0x10000, BLOCK_PAGES = BLOCK_SIZE / CAVE_ROOM, FULL_BLOCK = (1 << BLOCK_PAGES) - 1, MAX_BLOCKS = 64 };
enum { MAX_NEAR_QUERIES = 1024, MAX_FAILED = 64, REGION_SHIFT = 24, BLOCKS_AT_LOAD = 4, MAX_PROCS = 256 };

typedef struct {
	INT_PTR address;
	BYTE *start;
	size_t size;
	size_t total;
} Cave;

typedef struct {
	INT_PTR site;
	const void *spec;
	BYTE *start;
	AssembledCave image;
} PreparedCave;

typedef struct {
	ULONG_PTR low;
	ULONG_PTR high;
	ULONG_PTR granularity;
} NearRange;

typedef struct {
	BYTE *base;
	unsigned used;
	BOOL is_far;
} CaveBlock;

typedef struct {
	INT_PTR site;
	BOOL allocate;
	BOOL is_far;
	BOOL standalone;
	BYTE *start;
	BYTE *out;
	size_t room;
	AssembledCave *image;
	const char *why;
} AssembleCall;

typedef struct {
	BYTE *start;
	size_t code;
	size_t total;
	int owner;
	char name[ITEM_NAME_SIZE];
	char *listing;
	CaveLine *volatile lines;
} Proc;

static CaveAssembler assembler;
static PreparedCave prepared[MAX_PREPARED];
static int prepared_count;
static CaveBlock blocks[MAX_BLOCKS];
static int block_count;
static Proc procs[MAX_PROCS];
static volatile LONG proc_count;
static ULONG_PTR failed_regions[MAX_FAILED];
static int failed_count;
static BOOL reserved_at_load;
static int blocks_at_load;
static BOOL load_note_pending;

static void seal_cave(void *context, void *original)
{
	const Cave *cave = context;
	DWORD old;

	VirtualProtect(cave->start, cave->total, PAGE_READWRITE, &old);
	write_jump_back(cave->start + cave->size, original);
	VirtualProtect(cave->start, cave->total, PAGE_EXECUTE_READ, &old);
	FlushInstructionCache(GetCurrentProcess(), cave->start, cave->total);
}

static int place_cave(lua_State *L)
{
	Cave *cave = lua_touserdata(L, 1);

	install_code_hook(L, cave->address, cave->start, cave->size, cave->total, seal_cave, cave);
	return 0;
}

int try_cave(lua_State *L, INT_PTR address, const char *bytes, size_t size, BYTE **start)
{
	Cave cave = { address, NULL, size, size + JUMP_BACK_SIZE };

	cave.start = VirtualAlloc(NULL, size + JUMP_BACK_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!cave.start) {
		lua_pushfstring(L, "no free memory for a cave at %p", (void *)address);
		return CAVE_NO_MEMORY;
	}
	memcpy(cave.start, bytes, size);
	if (lua_cpcall(L, place_cave, &cave)) {
		VirtualFree(cave.start, 0, MEM_RELEASE);
		return CAVE_REFUSED;
	}
	*start = cave.start;
	return CAVE_OK;
}

void register_cave_assembler(CaveAssembler build)
{
	assembler = build;
}

static NearRange near_range(INT_PTR site)
{
	SYSTEM_INFO system;
	NearRange range;
	ULONG_PTR at = (ULONG_PTR)site, min_addr, max_addr;

	GetSystemInfo(&system);
	range.granularity = system.dwAllocationGranularity;
	min_addr = (ULONG_PTR)system.lpMinimumApplicationAddress;
	max_addr = (ULONG_PTR)system.lpMaximumApplicationAddress;
	range.low = at > NEAR_REACH ? at - NEAR_REACH : 0;
	range.low = range.low < min_addr ? min_addr : range.low;
	range.high = at <= max_addr && max_addr - at >= NEAR_REACH ? at + NEAR_REACH : max_addr;
	return range;
}

static BOOL block_in_range(ULONG_PTR base, const NearRange *range)
{
	return base >= range->low && base + BLOCK_SIZE <= range->high;
}

static CaveBlock *block_with_room(const NearRange *range)
{
	int i;

	for (i = 0; i < block_count; i++) {
		if (blocks[i].used != FULL_BLOCK && block_in_range((ULONG_PTR)blocks[i].base, range))
			return &blocks[i];
	}
	return NULL;
}

static CaveBlock *far_block_with_room(void)
{
	int i;

	for (i = 0; i < block_count; i++) {
		if (blocks[i].is_far && blocks[i].used != FULL_BLOCK)
			return &blocks[i];
	}
	return NULL;
}

static BYTE *reserve_block(ULONG_PTR at)
{
	return VirtualAlloc((void *)at, BLOCK_SIZE, MEM_RESERVE, PAGE_NOACCESS);
}

static BYTE *look_up(ULONG_PTR *up, const NearRange *range)
{
	MEMORY_BASIC_INFORMATION region;
	ULONG_PTR end, next;
	BYTE *found = NULL;

	if (!VirtualQuery((void *)*up, &region, sizeof region)) {
		*up = range->high;
		return NULL;
	}
	end = (ULONG_PTR)region.BaseAddress + region.RegionSize;
	if (region.State == MEM_FREE && end >= *up + BLOCK_SIZE)
		found = reserve_block(*up);
	next = (end + range->granularity - 1) & ~(range->granularity - 1);
	*up = end <= *up || next < end ? range->high : next;
	return found;
}

static BYTE *look_down(ULONG_PTR *down, const NearRange *range)
{
	MEMORY_BASIC_INFORMATION region;
	ULONG_PTR base;
	BYTE *found = NULL;

	if (!VirtualQuery((void *)*down, &region, sizeof region)) {
		*down = 0;
		return NULL;
	}
	if (region.State == MEM_FREE && region.RegionSize >= BLOCK_SIZE)
		found = reserve_block(*down);
	base = region.State == MEM_FREE ? *down : (ULONG_PTR)region.AllocationBase;
	*down = base >= range->granularity ? base - range->granularity : 0;
	return found;
}

static BYTE *search_near(INT_PTR site, const NearRange *range)
{
	ULONG_PTR step = range->granularity;
	ULONG_PTR aligned = (ULONG_PTR)site & ~(step - 1);
	ULONG_PTR down = aligned >= step ? aligned - step : 0;
	ULONG_PTR up = ((ULONG_PTR)site + step - 1) & ~(step - 1);
	ULONG_PTR top = range->high >= BLOCK_SIZE ? ((range->high - BLOCK_SIZE) & ~(step - 1)) : 0;
	BYTE *found = NULL;
	int queries, pick;

	if (up < (ULONG_PTR)site)
		up = range->high;
	for (queries = 0; !found && queries < MAX_NEAR_QUERIES; queries++) {
		BOOL can[3] = { up + BLOCK_SIZE <= range->high, down >= range->low, top >= range->low && top > up };

		for (pick = 0; pick < 3 && !can[(queries + pick) % 3]; pick++)
			;
		if (pick == 3)
			break;
		switch ((queries + pick) % 3) {
		case 0: found = look_up(&up, range); break;
		case 1: found = look_down(&down, range); break;
		default: found = look_down(&top, range); break;
		}
	}
	return found;
}

static BOOL failed_before(INT_PTR site)
{
	int i;

	for (i = 0; i < failed_count; i++) {
		if (failed_regions[i] == (ULONG_PTR)site >> REGION_SHIFT)
			return TRUE;
	}
	return FALSE;
}

static void remember_failure(INT_PTR site)
{
	if (failed_count < MAX_FAILED)
		failed_regions[failed_count++] = (ULONG_PTR)site >> REGION_SHIFT;
}

static CaveBlock *add_block(BYTE *base, BOOL is_far)
{
	blocks[block_count].base = base;
	blocks[block_count].used = 0;
	blocks[block_count].is_far = is_far;
	return &blocks[block_count++];
}

static CaveBlock *new_near_block(INT_PTR site, const NearRange *range)
{
	BYTE *base;

	if (block_count == MAX_BLOCKS || range->low + BLOCK_SIZE > range->high || failed_before(site))
		return NULL;
	base = search_near(site, range);
	if (!base) {
		remember_failure(site);
		return NULL;
	}
	return add_block(base, FALSE);
}

static CaveBlock *new_far_block(void)
{
	BYTE *base;

	if (block_count == MAX_BLOCKS)
		return NULL;
	base = VirtualAlloc(NULL, BLOCK_SIZE, MEM_RESERVE, PAGE_NOACCESS);
	return base ? add_block(base, TRUE) : NULL;
}

static NearRange game_image_range(void)
{
	BYTE *image = (BYTE *)GetModuleHandleW(NULL);
	IMAGE_NT_HEADERS *headers = (IMAGE_NT_HEADERS *)(image + ((IMAGE_DOS_HEADER *)image)->e_lfanew);
	NearRange range = near_range((INT_PTR)image);
	NearRange end = near_range((INT_PTR)image + headers->OptionalHeader.SizeOfImage - 1);

	range.low = end.low > range.low ? end.low : range.low;
	range.high = end.high < range.high ? end.high : range.high;
	return range;
}

void reserve_near_caves(void)
{
	INT_PTR image = (INT_PTR)GetModuleHandleW(NULL);
	NearRange range;

	/* a mode switch may free near memory that was full in the previous mode */
	failed_count = 0;
	if (reserved_at_load)
		return;
	reserved_at_load = TRUE;
	range = game_image_range();
	while (block_count < BLOCKS_AT_LOAD) {
		BYTE *base = search_near(image, &range);

		if (!base)
			break;
		add_block(base, FALSE);
	}
	blocks_at_load = block_count;
	load_note_pending = blocks_at_load < BLOCKS_AT_LOAD;
}

void log_cave_reservation(lua_State *L)
{
	char text[160];

	if (!load_note_pending)
		return;
	_snprintf_s(text, sizeof text, _TRUNCATE,
		"[memreader Plus] cave memory near the game's code: %d of %d blocks reserved at load, later asm caves search for more", blocks_at_load,
		BLOCKS_AT_LOAD);
	load_note_pending = !log_line(L, text);
}

Capacity cave_capacity(void)
{
	int used = 0, i;
	unsigned page;

	for (i = 0; i < block_count; i++) {
		for (page = 0; page < BLOCK_PAGES; page++)
			used += (int)((blocks[i].used >> page) & 1);
	}
	return (Capacity){ used, block_count * BLOCK_PAGES, MAX_BLOCKS * BLOCK_PAGES };
}

static BYTE *take_page(CaveBlock *block)
{
	unsigned page = 0;
	BYTE *start;

	while (block->used & (1u << page))
		page++;
	start = VirtualAlloc(block->base + page * CAVE_ROOM, CAVE_ROOM, MEM_COMMIT, PAGE_READWRITE);
	if (start)
		block->used |= 1u << page;
	return start;
}

static BYTE *allocate_cave(INT_PTR site, BOOL *is_far)
{
	NearRange range = near_range(site);
	CaveBlock *block = block_with_room(&range);

	*is_far = FALSE;
	if (!block)
		block = new_near_block(site, &range);
	if (!block) {
		block = far_block_with_room();
		if (!block)
			block = new_far_block();
		*is_far = block != NULL;
	}
	return block ? take_page(block) : NULL;
}

static void give_back_page(BYTE *start)
{
	int i;

	for (i = 0; i < block_count; i++) {
		if (start >= blocks[i].base && start < blocks[i].base + BLOCK_SIZE) {
			VirtualFree(start, CAVE_ROOM, MEM_DECOMMIT);
			blocks[i].used &= ~(1u << (unsigned)((start - blocks[i].base) / CAVE_ROOM));
			break;
		}
	}
}

static void free_listing(AssembledCave *image)
{
	if (image->listing)
		HeapFree(GetProcessHeap(), 0, image->listing);
	if (image->lines)
		HeapFree(GetProcessHeap(), 0, image->lines);
	image->listing = NULL;
	image->lines = NULL;
}

static void free_prepared(PreparedCave *cave)
{
	if (cave->start)
		give_back_page(cave->start);
	cave->start = NULL;
	free_listing(&cave->image);
}

static int run_assembler(lua_State *L)
{
	AssembleCall *call = lua_touserdata(L, 2);

	if (call->allocate) {
		call->start = allocate_cave(call->site, &call->is_far);
		call->out = call->start;
	}
	if (call->start)
		call->why = assembler(L, 1, call->site, (INT_PTR)call->start, call->out, call->room, call->standalone, call->image);
	return 0;
}

static int assemble_safely(lua_State *L, int spec, AssembleCall *call)
{
	BOOL was;
	int failed;

	memset(call->image, 0, sizeof *call->image);
	lua_pushcfunction(L, run_assembler);
	lua_pushvalue(L, spec);
	lua_pushlightuserdata(L, call);
	was = mark_running(TRUE);
	failed = lua_pcall(L, 2, 0, 0);
	mark_running(was);
	if (failed && !lua_isstring(L, -1)) {
		lua_pop(L, 1);
		lua_pushliteral(L, "the cave table raised an error");
	}
	if (!failed && !call->start) {
		lua_pushliteral(L, "no free memory for the cave");
		return CAVE_NO_MEMORY;
	}
	if (!failed && call->why) {
		if (call->is_far && strstr(call->why, "out of rel32 reach of the cave"))
			lua_pushfstring(L, "%s (no free memory near the game's code, so the cave fell back to far memory)", call->why);
		else
			lua_pushstring(L, call->why);
		failed = 1;
	}
	if (failed)
		free_listing(call->image);
	return failed ? CAVE_REFUSED : CAVE_OK;
}

static int build_asm_cave(lua_State *L, INT_PTR site, int spec, PreparedCave *cave)
{
	AssembleCall call = { site, TRUE, FALSE, FALSE, NULL, NULL, CAVE_ROOM, &cave->image, NULL };
	int result = assemble_safely(L, spec, &call);

	cave->site = site;
	cave->spec = lua_topointer(L, spec);
	cave->start = call.start;
	if (result != CAVE_OK)
		free_prepared(cave);
	return result;
}

int prepare_asm_cave(lua_State *L, INT_PTR site, int spec)
{
	int result;

	if (prepared_count == MAX_PREPARED) {
		lua_pushliteral(L, "too many caves in one batch");
		return CAVE_REFUSED;
	}
	result = build_asm_cave(L, site, spec, &prepared[prepared_count]);
	if (result == CAVE_OK)
		prepared_count++;
	return result;
}

static BOOL take_prepared(INT_PTR site, const void *spec, PreparedCave *cave)
{
	int i;

	for (i = 0; i < prepared_count; i++) {
		if (prepared[i].site == site && prepared[i].spec == spec) {
			*cave = prepared[i];
			prepared[i] = prepared[--prepared_count];
			return TRUE;
		}
	}
	return FALSE;
}

void release_prepared_caves(void)
{
	while (prepared_count > 0)
		free_prepared(&prepared[--prepared_count]);
}

static char *build_echo_text(const char *name, INT_PTR site, BYTE *start, const AssembledCave *image)
{
	const char *listing = image->listing ? image->listing : "";
	size_t size = strlen(listing) + HEADER_SIZE + strlen(name), used;
	char *text = HeapAlloc(GetProcessHeap(), 0, size);

	if (!text)
		return NULL;
	if (site)
		_snprintf_s(text, size, _TRUNCATE, "cave %s at 0x%llx -> 0x%llx, %u bytes\n%s", name, (UINT64)site,
			(UINT64)(ULONG_PTR)start, (unsigned)image->code, listing);
	else
		_snprintf_s(text, size, _TRUNCATE, "proc %s at 0x%llx, %u bytes\n%s", name, (UINT64)(ULONG_PTR)start,
			(unsigned)image->code, listing);
	used = strlen(text);
	while (used > 0 && text[used - 1] == '\n')
		text[--used] = '\0';
	return text;
}

int try_asm_cave(lua_State *L, INT_PTR site, int spec, const char *name, BYTE **start)
{
	PreparedCave cave;
	Cave install;
	DWORD old;
	int result = take_prepared(site, lua_topointer(L, spec), &cave) ? CAVE_OK : build_asm_cave(L, site, spec, &cave);

	if (result != CAVE_OK)
		return result;
	install.address = site;
	install.start = cave.start;
	install.size = cave.image.code;
	install.total = cave.image.total;
	VirtualProtect(cave.start, cave.image.total, PAGE_EXECUTE_READ, &old);
	if (lua_cpcall(L, place_cave, &install)) {
		free_prepared(&cave);
		return CAVE_REFUSED;
	}
	set_cave_listing(site, build_echo_text(name, cave.site, cave.start, &cave.image), cave.image.lines);
	cave.image.lines = NULL;
	free_listing(&cave.image);
	*start = cave.start;
	return CAVE_OK;
}

static BOOL same_part(const BYTE *a, const BYTE *b, size_t from, size_t to)
{
	return to <= from || memcmp(a + from, b + from, to - from) == 0;
}

const char *compare_asm_cave(lua_State *L, INT_PTR site, int spec)
{
	static BYTE copy[CAVE_ROOM];
	BYTE *start = cave_start(site);
	AssembledCave image;
	AssembleCall call = { site, FALSE, FALSE, FALSE, start, copy, sizeof copy, &image, NULL };

	if (!start)
		return different_change;
	if (assemble_safely(L, spec, &call) != CAVE_OK)
		return lua_tostring(L, -1);
	free_listing(&image);
	if (image.total != cave_length(site) || !same_part(copy, start, 0, image.code) || !same_part(copy, start, image.code + JUMP_BACK_SIZE, image.total))
		return different_change;
	return NULL;
}

static Proc *find_proc(INT_PTR start)
{
	int i, count = (int)proc_count;

	for (i = 0; i < count; i++) {
		if ((INT_PTR)procs[i].start == start)
			return &procs[i];
	}
	return NULL;
}

int try_asm_proc(lua_State *L, int owner, const char *name, int spec, BYTE **start)
{
	INT_PTR anchor = (INT_PTR)GetModuleHandleW(NULL);
	AssembledCave image;
	AssembleCall call = { anchor, TRUE, FALSE, TRUE, NULL, NULL, CAVE_ROOM, &image, NULL };
	DWORD old;
	int result;
	Proc *proc;

	if (proc_count == MAX_PROCS) {
		lua_pushliteral(L, "at most 256 procs per game session");
		return CAVE_REFUSED;
	}
	result = assemble_safely(L, spec, &call);
	if (result != CAVE_OK) {
		if (call.start)
			give_back_page(call.start);
		return result;
	}
	VirtualProtect(call.start, image.total, PAGE_EXECUTE_READ, &old);
	FlushInstructionCache(GetCurrentProcess(), call.start, image.total);
	proc = &procs[proc_count];
	proc->start = call.start;
	proc->code = image.code;
	proc->total = image.total;
	proc->owner = owner;
	strcpy_s(proc->name, sizeof proc->name, name);
	proc->listing = build_echo_text(name, 0, call.start, &image);
	proc->lines = image.lines;
	image.lines = NULL;
	free_listing(&image);
	_WriteBarrier();
	proc_count++;
	*start = call.start;
	return CAVE_OK;
}

const char *compare_asm_proc(lua_State *L, BYTE *start, int spec)
{
	static BYTE copy[CAVE_ROOM];
	const Proc *proc = find_proc((INT_PTR)start);
	AssembledCave image;
	AssembleCall call = { 0, FALSE, FALSE, TRUE, start, copy, sizeof copy, &image, NULL };

	if (!proc)
		return different_change;
	if (assemble_safely(L, spec, &call) != CAVE_OK)
		return lua_tostring(L, -1);
	free_listing(&image);
	if (image.total != proc->total || memcmp(copy, start, image.total) != 0)
		return different_change;
	return NULL;
}

const char *proc_listing(INT_PTR start)
{
	const Proc *proc = find_proc(start);

	return proc ? proc->listing : NULL;
}

BOOL describe_proc_code(ULONG_PTR address, char *out, size_t size)
{
	int i, count = (int)proc_count;

	for (i = 0; i < count; i++) {
		const Proc *proc = &procs[i];
		size_t offset;
		const CaveLine *line;

		if (address < (ULONG_PTR)proc->start || address >= (ULONG_PTR)proc->start + proc->total)
			continue;
		if (!out)
			return TRUE;
		offset = address - (ULONG_PTR)proc->start;
		_snprintf_s(out, size, _TRUNCATE, "Plus proc %s/%s, +0x%llx", owner_name(proc->owner), proc->name, (unsigned long long)offset);
		line = cave_line_at(proc->lines, offset);
		if (line)
			append_cave_line(out, size, proc->start, line);
		return TRUE;
	}
	return FALSE;
}

static int l_code_cave(lua_State *L)
{
	INT_PTR address = pointer_argument(L, 1);
	size_t size;
	const char *bytes = luaL_checklstring(L, 2, &size);
	BYTE *start = NULL;
	int result;

	note_use(L, USE_CAVE);
	if (!address)
		return luaL_argerror(L, 1, "address is NULL");
	if (size == 0)
		return luaL_argerror(L, 2, "no cave bytes");
	result = try_cave(L, address, bytes, size, &start);
	if (result == CAVE_NO_MEMORY)
		return luaL_error(L, "%s", lua_tostring(L, -1));
	if (result == CAVE_REFUSED)
		return lua_error(L);
	note_anonymous_cave(L, address);
	push_value(L, VALUE_POINTER, (INT_PTR)start);
	return 1;
}

const luaL_Reg cave_functions[] = {
	{ "code_cave", l_code_cave },
	{ NULL, NULL }
};
