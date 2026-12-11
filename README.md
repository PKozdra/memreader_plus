# memreader Plus (TWWH3)

memreader Plus is a Lua module that lets mod scripts for Total War: WARHAMMER III read and write the game's memory, call game functions, and hook them to change what they do.

Based on [memreader by Cpecific](https://github.com/Cpecific/twwh2-memreader), who wrote the WH2 and the WH3 build. Cpecific's module was based on [squeek502/memreader](https://github.com/squeek502/memreader).

Was made to work on Windows x64, but is also compatible with Proton on Linux.

Mods written for memreader will keep working when memreader Plus is installed: `_G.memreader` has the same functions, arguments and result types as memreader 1.2. However, where 1.2 gave a buggy result, or at least one that probably wasn't intended, memreader Plus gives the right one. A mod that relied on one of those bugs can behave differently. `_G.memreader_plus` is the same table as `_G.memreader`, and the new functions are in both.

## What changed from memreader 1.2 by Cpecific

### New

- `call` runs a function from the game's code with arguments you pass from Lua and gives you its return value. You can use it to look up a DB row or to hash a string the way the game does. See [Calling game functions](#calling-game-functions).

- `hook_site` runs a callback at an instruction in the middle of a function and lets it read and change the registers. `code_cave` puts machine code you write at an address, and `assemble` turns x64 assembly text into that code. See [Hooking game functions](#hooking-game-functions).

- `hook` makes your Lua callback run every time the game calls a given function. The callback can read or change the arguments, replace the return value, or skip the game's function completely. Several mods can hook the same function. See [Hooking game functions](#hooking-game-functions).

- `find_pattern` searches the game's code for a byte pattern and returns its address. A mod that finds its addresses this way keeps working after a game patch, as long as the bytes it searches for did not change. memreader Plus keeps each result for the game session, so a mod that searches again in the next game mode gets its addresses at once. `read_original` reads code as it was before a hook or patch changed it.

- When the game crashes while a script is running, memreader Plus writes a text file with the Lua call stack and the list of loaded mods. `write_runtime_report` writes the same kind of report on request, while the game runs. See [Crash reports](#crash-reports) and [Runtime report](#runtime-report).

- `patcher` gives your mod a handle for links, patches, caves, frames and relocations that are recorded under the mod's name. Links can run before or after a game function, with a priority, and a callback that fails stays attached. `batch` writes several patches as one unit, and `sites` describes them as a table. Crash reports list every change by mod and name. See [Patching with owners](#patching-with-owners).

- `game_alloc`, `patch`, `vector_insert` and `string_set` change game data in place: memory from the game's heap, code patches that check the old bytes first, CA vectors that grow and shrink, and CA strings set to new text. `map_add_key` and `list_insert` add entries to the game's hash maps and lists. See [Changing game data](#changing-game-data).

- `read_pack_file` reads any file from the loaded packs, text or binary, the same way the game reads the vanilla files. See [Reading files from packs](#reading-files-from-packs).

- `file_edit` changes the text of a game file, such as a UI layout, each time the game reads it. Several mods can edit the same vanilla file without shipping a copy of it. With `file_edit_list`, `file_edit_preview`, `file_edit_apply`, `file_edit_remove`, `file_edit_status` and `set_file_edits` you can look at the edits, try ops on a text, remove an edit and turn edits off. `memreader_plus.twui` writes the ops of a layout edit for you from component ids. See [Editing game files as they load](#editing-game-files-as-they-load).

- There are new read functions for `CA::UniString` text (`read_unistring`), for 64-bit integers and doubles, and for null checks (`is_null`). `read_struct`, `read_vector`, `read_list` and `read_chain` read a whole structure in one call.

### Fixes

- Reads of 1 KB or more no longer crash the game. `div`, `gt`, `lt` and `tonumber` treat `int8` to `int32` as signed. `add(pointer, -16)` subtracts 16. A typed value used as an offset is no longer ignored. `read_string` reads short CA strings (up to 14 characters, stored inline) correctly.

- `hook_site`, `code_cave` and site entries no longer refuse some valid sites. The check for jump tables that point into a site mistook some of the exe's unwind data, which Windows reads to walk the stack, for such tables, and the call failed with `refused:`. memreader Plus now skips that data, and a site that a real jump table points into is still refused.

- Plain reads are several times faster. memreader Plus copies the memory directly, with a guard against bad addresses, instead of calling `ReadProcessMemory`: about 120 ns instead of about 800 ns for a `read_uint32` in game. A bad address still gives a Lua error.

Every difference, with before and after values, is in [Differences from memreader 1.2](#differences-from-memreader-12).

## Contents

- [Quick look](#quick-look)
- [Installation](#installation)
- [Before you start](#before-you-start)
- [Reading structures](#reading-structures)
- [Game structures](#game-structures)
- [Calling game functions](#calling-game-functions)
- [Hooking game functions](#hooking-game-functions)
- [Changing game data](#changing-game-data)
- [Patching with owners](#patching-with-owners)
- [Reading files from packs](#reading-files-from-packs)
- [Editing game files as they load](#editing-game-files-as-they-load)
- [Understanding userdata](#understanding-userdata)
- [Crash reports](#crash-reports)
- [Runtime report](#runtime-report)
- [Both mods installed](#both-mods-installed)
- [Other mods that use memreader Plus](#other-mods-that-use-memreader-plus)
- [API reference](#api-reference)
- [Differences from memreader 1.2](#differences-from-memreader-12)
- [Building from source](#building-from-source)
- [Credits and license](#credits-and-license)

## Quick look

```lua
local mr = assert(_G.memreader)
local ptr = mr.base -- the game's exe in memory: 0x0000000140000000
out(mr.tostring(ptr)) -- 0000000140000000
-- read the pointer at address (base + 0x03601F98)
ptr = mr.read_pointer(ptr, '\152\31\96\3') -- 0x03601F98 as 4 raw bytes (uint32)
-- if (ptr == NULL)
if mr.is_null(ptr) then return end
-- read the value at address (ptr + 0x14)
local luaNumber = mr.read_int32(ptr, 0x14)
-- Lua numbers in the game are 32-bit floats. Precision drops after 0x00FFFFFF (16,777,215).
local rawNumber = mr.read_int32(ptr, 0x14, true) -- returns an exact typed value (userdata)
assert(luaNumber == mr.tonumber(rawNumber)) -- conversion to a Lua number
-- !!! DO NOT USE BASIC LUA OPERATORS ON RETURNED userdata !!!
-- !!! USE THE LIBRARY FUNCTIONS INSTEAD                    !!!
rawNumber = mr.add(rawNumber, 0x0150) -- also: sub, mult, div

-- CA::String: text stored inline (up to 14 characters) or behind a pointer
local name = mr.read_string(ptr, 0x20) -- ex: Adam
-- a pointer to a CA::String
local name2 = mr.read_string(ptr, 0x30, true) -- ex: Adam
-- CA::UniString (wide characters), returned as UTF-8 text
local title = mr.read_unistring(ptr, 0x40) -- ex: Adam

-- CA vector: { UINT32 capacity; INT32 size; T *data; }
local size, pdata = mr.read_array(ptr, 0x50)
-- or read every element in one call: an array of numbers
local values = mr.read_vector(ptr, 0x50, { 0, 'int32' }, 4)

-- a script interface object gives you the address of the game object behind it
local character = cm:get_faction('wh_main_emp_empire'):faction_leader()
local chptr = mr.ud_topointer(character)
tostring(character) -- ex: CHARACTER_SCRIPT_INTERFACE (0000000049376488)
mr.tostring(chptr) -- ex: 0000000049376488

-- here's how you can call a function in the game's code: its hash function (MurmurHash3, 32-bit)
-- it turns a text into a number, and the same text always gives the same number
-- the game uses that number to find entries in its string-key tables, such as the key map of a DB table, so this gives you the number it would look up:

-- 1. find the function by the bytes it starts with (they survive game patches that do not touch it)
local address, count = mr.find_pattern('48 89 5C 24 08 44 8B CA 8B DA 41 C1 E9 02 41 BA ED 5E 54 4A')
assert(count == 1)
-- 2. the function reads its text from memory, so put the text in a buffer you allocate
local key = 'wh2_main_hef_bow_arrow'
local text = mr.alloc(#key + 1)
mr.write(text, 0, key)
-- 3. call it: a pointer to the text and its length go in, a 32-bit number comes out
local hash = mr.call(address, 'uint32(pointer, uint32)', text, #key)
out(mr.tostring(hash)) -- 1628994413 (0x61187B6D)

-- a hook runs your Lua function whenever the game calls the function you hooked
-- this one tells the game how many units an army may have (20)
-- armies above 20 units can crash the end turn unless other parts of the game are fixed too, so use this only to try hooks out
local unit_cap, found = mr.find_pattern('80 B9 ?? ?? ?? ?? ?? 73 ?? 48 8B 81 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? 48 8B 81 ?? ?? ?? ?? B9 ?? ?? ?? ?? 8B 80 ?? ?? ?? ?? 3B C1 0F 47 C1 C3 B8 ?? ?? ?? ?? C3')
assert(found == 1)
mr.hook(unit_cap, 'uint32(pointer)', function(faction)
	return 30 -- the game now allows 30 units in every army, player and AI
end)
local army = cm:get_faction('wh_main_emp_empire'):military_force_list():item_at(0)
out(army:unit_count_limit()) -- 30
mr.unhook(unit_cap) -- back to 20
```

The addresses and offsets above are examples. Real ones depend on the game build and the structure you read.

## Installation

### Players

Subscribe to memreader Plus on the Steam Workshop and enable it in the launcher. A mod that requires memreader also works with memreader Plus instead, and you can enable both together. memreader Plus loads `twwh3-memreader_plus.dll` from the folder of `Warhammer3.exe`. When the file is missing there, or differs from the copy in the pack, memreader Plus writes it first.

### Modders

List memreader Plus as a required item of your mod, and use the module from your script:

```lua
local mr = _G.memreader_plus
```

Read `_G.memreader_plus` inside a function or a listener, or from a script in `script/campaign/mod`. Do not read it at the top of a file in `script/_lib/mod`: those files load in alphabetical order, and yours may run before memreader Plus has loaded, when the global is still `nil`.

## Before you start

### Numbers lose precision above 16,777,216

Lua numbers in the game are 32-bit floats. `read_int32`, `read_uint32` and the other integer reads return a plain number unless the third argument is `true`, which returns an exact typed value instead. Pass `true` when the value can be large, such as an address, an ID, a hash or a `uint32` field. A constant you write in your script is also a Lua number and is rounded the same way: `0x2480833` becomes `0x2480834`, so `add(base, 0x2480833)` is one byte off. Write large constants as raw bytes (`'\51\8\72\2'`), add exact parts (`add(add(base, 0x2480000), 0x833)`), or find the address with `find_pattern`.

### Typed values have no operators

Pointers and typed integers are userdata without metatables. `+`, `-`, `<` and the other operators do not work on them. Use the library functions:

```lua
local ptr = base + 32 * idx -- does not work
local ptr = mr.add(base, 32 * idx) -- works
local diff = mr.sub(ptr, base)
```

`==` does work: the same type and value always give the same userdata, so `a == b` and `t[v]` work for pointers and typed integers. Values made by Cpecific's DLL are different objects even when they hold the same value. Compare them with `eq`. `cm:set_saved_value` cannot store userdata. To keep an integer in a saved game, store `mr.tostring(v)` and restore it with `mr.uint32(tonumber(text))`, which is exact when the value is below 16,777,216. Don't save a pointer: heap addresses change every run.

### Searching bytes you read

Use `string.find_lua(bytes, text, 1, true)`. CA replaced `string.find` with a UTF-8 version that searches for plain text only. Called with a fourth argument, it returns nothing and breaks CA's other Lua functions (UI included) until the game mode ends.

### Multiplayer

Reading memory never desyncs. Decisions based on pointer values, on the order of pointers, or on memory that only one player has (such as UI state) can desync. Change the game model only from data every client shares, and only with calls, hooks and writes that every client makes.

## Reading structures

These four functions read many fields in one call. You describe the memory layout with fields. A field is `{ offset, type }` and reads what `read_<type>(p, offset)` would read:

| Field | Result |
|---|---|
| `{ off, 'uint8' }` .. `{ off, 'int32' }` | number |
| `{ off, 'uint32', true }` | exact typed value, like `read_uint32(p, off, true)` |
| `{ off, 'int64' }`, `{ off, 'uint64' }` | exact typed value |
| `{ off, 'float' }`, `{ off, 'double' }`, `{ off, 'boolean' }` | number or boolean |
| `{ off, 'string' }`, `{ off, 'unistring' }` | text of a `CA::String` or `CA::UniString` |
| `{ off, 'address' }` | the pointer `p + off`, without a read |
| `{ off, 'pointer' }` | pointer, or `false` when NULL |
| `{ off, 'pointer', field }` | follows the pointer and reads `field` there, or gives `false` when it is NULL |
| `{ off, 'struct', layout }` | a table, where `layout` is `{ name = field, ... }` |
| `{ off, 'vector', field, stride }` | a CA vector at `off`: an array, `field` read in each element |
| `{ off, 'list', field }` | a CA list (also the node list of a CA hash map): `field` read in each node |

#### `read_struct(pointer, offset, layout): table`
Returns a table with one entry for each name in the layout.
#### `read_vector(pointer, offset, field, stride): table`
Returns an array of the vector's elements. `stride` is the size of one element, from 1 to 16,777,215.
#### `read_list(pointer, offset, field): table`
Returns an array in list order. `field` offsets count from the node: links at +0 and +8, the value from +0x10.

In these three functions `offset` can be `nil` (0), but you can't leave it out, because the layout or field is always the third argument.
#### `read_chain(pointer, off1, off2, ...): pointer | nil`
Does what `read_pointer(read_pointer(p, off1), off2) ...` does, but returns `nil` as soon as a pointer is NULL.

```lua
local mr = memreader_plus
local NODE = { key = { 0x00, 'pointer', { 0x08, 'pointer', { 0x08, 'string' } } }, points = { 0x10, 'uint8' } }
local tiers = mr.read_vector(details, 0x200, { 0, 'vector', { 0, 'struct', NODE }, 48 }, 16)
local xp = mr.read_vector(xp_table, 0, { 0, 'int32' }, 4)
local keys = mr.read_list(map, 0, { 0, 'struct', { key = { 0x10, 'string' }, row = { 0x20, 'uint32' } } })
local target = mr.read_chain(object, 0x10, 0x28)
```

- A NULL pointer comes back as `false`, so arrays have no gaps and a check like `if row.mount then` works.

- Each result has the type its field names, whatever bytes are in memory. Integers are numbers unless the field has `true`. `int64`, `uint64` and `address` fields always give typed values. A plain `pointer` field gives a typed pointer or `false`, and a `pointer` field with an inner field gives what the inner field reads.

- Offsets are whole numbers from 0 to 16,777,215, and strides from 1 to 16,777,215. `read_chain` refuses larger number offsets, because they have already lost precision. Pass a typed value instead.

- To keep a wrong layout from freezing or crashing the game, fields can nest at most 16 levels deep, and one call reads at most 131,072 vector or list elements and 131,072 structs. Going over a limit is an error.

- `read_list` checks each list as it reads it. Every node's back link must point to the previous node, and the number of nodes must match the list's size. If the list changes while it is being read, the call fails with an error.

- An error message names the field where the read failed, for example `tiers[3].nodes[12].key: failed to read memory`.

- A field costs about 0.3 µs in game. These functions are shorter to write and add the checks above, but they are not faster than reading the fields one by one.

## Game structures

Most of the memory you read is built from a few container types of the game. This section lists their layouts and where the game uses them, with offsets that can change in any game patch.

The names for the containers are `CA::String`, `CA::UniString`, `CA_STD::VECTOR`, `CA_STD::LIST` and `CA_STD::UNORDERED`. The rest of this README calls the last three CA vector, CA list and CA hash map.

### `CA::String`

```c
union CA_STRING {             // 16 bytes
    struct {                  // long text
        UINT32 length;        // +0x00
        UINT32 capacity;      // +0x04
        char  *data;          // +0x08
    };
    struct {                  // short text, up to 14 characters
        char text[15];        // +0x00 the characters and a terminating zero
        BYTE tag;             // +0x0F high nibble 8 marks this form, low nibble is the length
    };
};
```

Read it with `read_string` or the field type `string`. The game uses it for the name of a DB table (`DATABASE_TABLE` +0x58, a pointer to the string), the key of a region (`REGION` +0x78, a pointer) and the key of a unit record (`MAIN_UNIT_RECORD` +0x3E0, where the 16-byte string is part of the record and not behind a pointer).

### `CA::UniString`

```c
union CA_UNISTRING {          // 16 bytes
    struct {                  // long text
        UINT32   length;      // +0x00 in wide characters
        UINT32   capacity;    // +0x04
        wchar_t *data;        // +0x08
    };
    struct {                  // short text, up to 7 characters
        wchar_t text[7];      // +0x00 the characters
        BYTE tag;             // +0x0F as in CA::String
    };
};
```

Read it with `read_unistring` or the field type `unistring`. The game almost never stores one inline, so nearly every UniString you meet is on the heap. Localised text in DB records is a pointer to a UniString, for example the culture name (`CULTURE_RECORD` +0x28, "Kislev") and the on-screen name of a land unit (`UNIT_LAND_RECORD` +0x128, "Tomb Guard"). Before a campaign loads, the pointer at +0x128 can be NULL.

### `CA_STD::VECTOR` (CA vector)

```c
struct CA_STD_VECTOR {        // 16 bytes
    UINT32 capacity;          // +0x00
    INT32 size;               // +0x04
    T    *data;               // +0x08 the elements, one after another
};
```

Read it with `read_array`, `read_vector` or the field type `vector`. The game uses it for the rows of a DB table (`DATABASE_TABLE` +0x08), the factions of the world (`WORLD` +0xA0), the characters, regions and armies of a faction (`FACTION` +0xF20, +0xF38, +0xF60) and the units of an army (`MILITARY_FORCE` +0x6D0).

### `CA_STD::LIST` (CA list)

```c
struct CA_STD_LIST_NODE {
    CA_STD_LIST_NODE *prev;   // +0x00 NULL for the first node
    CA_STD_LIST_NODE *next;   // +0x08
    T                 value;  // +0x10
};

struct CA_STD_LIST {          // 0x18 bytes
    INT32             size;   // +0x00
    UINT32            pad;    // +0x04
    CA_STD_LIST_NODE *last;   // +0x08 the address of this field, list + 8, is the end marker
    CA_STD_LIST_NODE *first;  // +0x10
};
```

Read it with `read_list` or the field type `list`. You mostly meet lists as the node list inside a hash map.

### `CA_STD::UNORDERED` (CA hash map)

```c
struct CA_STD_UNORDERED {     // 0x30 bytes
    CA_STD_LIST   nodes;      // +0x00 every entry, grouped by bucket
    CA_STD_VECTOR buckets;    // +0x18 the first node of each bucket, one more entry than there are buckets
    float         max_load;   // +0x28
};                            // a node is a list node with the key at +0x10 and the value after it
```

A string key is hashed with MurmurHash3 (32-bit), and the bucket is the hash modulo the number of buckets. Read it with `read_list` on the map. That walks every node and does no lookup. The game uses it for the key map of a DB table (`DATABASE_TABLE` +0x28, key to row number) and for the faction by key in the world (`WORLD` +0xF0).

The game also has tree maps (`CA_STD::MAP`). memreader Plus has no reader for them.

The vector of factions in the world holds the faction pointers themselves. The vectors in a faction and in an army hold pointers to a link, and the game object is the first field of that link, so you read two pointers per element.

For a script interface object, `ud_topointer` returns the address of the interface, and the game object is the pointer at +0x10 in it. This holds for factions, characters, armies and the world. This example reads the character numbers (`command_queue_index`) of a faction:

```lua
local faction_i = cm:get_faction('wh3_dlc29_nag_host_of_nagash')
local faction = mr.read_pointer(mr.ud_topointer(faction_i), 0x10)
local cqis = mr.read_vector(faction, 0xf20, { 0, 'pointer', { 0, 'pointer', { 0x110, 'uint32' } } }, 8)
out(table.concat(cqis, ',')) -- ex: 1,2,1068
local nagash = cm:get_character_by_cqi(cqis[1])
out(nagash:character_subtype_key()) -- wh3_dlc29_nag_nagash
```

The list holds the same numbers, in the same order, as `faction_i:character_list()`. Only the first ones stay the same between campaigns. Later numbers depend on how many characters the game created before them.

To read a DB table, find the game's list of tables, pick the table whose name (`read_string(table, 0x58, true)`) you want, then read its rows with `read_array(table, 0x08)` and its keys with `read_list(table, 0x28, ...)`. `find_projectiles` in `tests/ingame_smoke.lua` shows one way to find the `projectiles` table. The key of a record sits at a different place in each table, so take the keys from the key map. In the unmodded game, the `cultures` table has 28 rows and 28 keys.

## Calling game functions

`call(address, signature, ...)` calls the game's code at `address` and returns its result. The signature is written like a C prototype with the type names below:

```lua
local result = mr.call(address, 'double(int32, float, pointer)', 5, 0.5, p)
```

| In the signature | Pass | Result |
|---|---|---|
| `pointer` | a pointer, exactly 8 raw bytes, or `nil` for NULL | pointer |
| `uint8` .. `int32`, `int64`, `uint64` | a typed value, raw bytes, or a whole number from -16,777,215 to 16,777,215 that fits the type | typed value |
| `boolean` | `true` or `false` | boolean |
| `float`, `double` | a number | number |
| `void` | (result only) | nothing |

#### `call(address: pointer, signature: string, ...): result`
Calls the function. At most 16 arguments, and the count must match the signature. `address` must be in executable memory: the game's code, a function in another DLL, a code cave, a proc, or the `original` that `hook_info` returns. Any other address is refused.
#### `call_locked(lock: pointer, kind: string, address: pointer, signature: string, ...): result`
Acquires the Windows lock at `lock`, calls `address` with the same signature and fault guard as `call`, and releases the lock before returning or raising a Lua error if the call crashes. `kind` is `'critical_section'` (for a `CRITICAL_SECTION`), `'srw_exclusive'` or `'srw_shared'` (for an `SRWLOCK`). `lock` must be writable and aligned to 8 bytes. `memreader_plus.supports.call_locked` is `true` on a Plus that has it.
#### `alloc(size: float): pointer`
Returns a pointer to `size` zeroed bytes (aligned to 16 bytes, 1 byte to 16 MiB), for a function's arguments or results. Fill it with `write`. There is no `free`: the memory lives until the next game mode switch, and all `alloc` blocks of one mode together hold at most 16 MiB. Allocate a buffer once and reuse it.
#### `virtual_alloc(size: float | int): pointer | nil, string`
Allocates `size` zeroed readable and writable bytes with `VirtualAlloc` (1 byte to 512 MiB, accepted as a whole number or a typed integer). Unlike `alloc`, the block survives mode switches and stays allocated until you pass it to `virtual_free` or the game closes. At most 256 active blocks and 1 GiB in total across the session. Over a limit, or when Windows is out of memory, it answers `nil` and the reason (`at most 256 active virtual_alloc blocks`, `virtual_alloc total limit reached` or `out of memory`).
#### `virtual_free(address: pointer): true | nil, string`
Releases a block that `virtual_alloc` returned. Any other address answers `nil, 'address was not allocated by virtual_alloc'`.

memreader Plus refuses an integer argument that it cannot pass on exactly. A plain number must be whole, below 16,777,216 and inside the type's range (`uint8` takes 0 to 255). Anything else is an error that names the argument. A hash written in the script, such as `0x61187b6d`, is already `0x61187b80` as a Lua number, and passing it on would call the game with a wrong value. Pass large values as typed values (`read_uint32(p, off, true)`, `add`) or as raw bytes (`'\109\123\24\97'`). Typed values and bytes are cut to the type like a C cast: a `uint32` of 300 passed as `uint8` gives 44. A string is read as raw bytes, not as digits: `'12'` is 12849.

Use the type names from the table, in lower case. Other type names are not accepted. Write `longlong` as `int64`, `ulonglong` as `uint64`, `int` and `uint` as `int32` and `uint32`, `short` and `ushort` as `int16` and `uint16`, `char` and `byte` as `int8` and `uint8`, `bool` as `boolean`, and every pointer (`char *`, `void *`, `Foo *`) as `pointer`.

Methods and structs follow the Microsoft x64 calling convention:

- `this` is the first `pointer` argument.

- Check the function's signature before you call a function that returns a class or struct. Many of them return it through a hidden buffer. The caller passes the buffer as an extra `pointer` argument, and the function returns that same pointer. Pass the buffer yourself (`alloc`) and use `pointer` as the result.

- A free function returns a plain struct of 1, 2, 4 or 8 bytes in RAX: write it as `uint8` .. `uint64` in the signature. Any other size, and any class with a constructor, destructor, base class or virtual functions, comes back through the hidden buffer, which is then the first argument. A method returns every class or struct through the hidden buffer, even a plain one of 8 bytes or less, and the buffer comes right after `this`.

- A struct passed by value goes in as `uint8` .. `uint64` holding its bytes when it is 1, 2, 4 or 8 bytes. Any other size goes in as a `pointer` to a copy, which the called function may change. A class with a destructor passed by value (a `CA::String` parameter without `&`) is destroyed by the called function.

- Varargs functions (`printf` style) take `double` for every floating-point value, never `float`.
- `__vectorcall` functions and SSE vector (`__m128`) arguments or results are not supported.

This example builds a `CA::String` in its long form in one reused buffer and uses it for a lookup:

```lua
local MAX_KEY_LENGTH = 255
local key_buffer

local function ca_string(text)
	assert(#text <= MAX_KEY_LENGTH, 'key too long')
	key_buffer = key_buffer or mr.alloc(16 + MAX_KEY_LENGTH + 1)
	mr.write(key_buffer, 16, text .. '\0')
	mr.write(key_buffer, 0, mr.uint32(#text))
	mr.write(key_buffer, 4, mr.uint32(#text))
	mr.write(key_buffer, 8, mr.add(key_buffer, 16))
	return key_buffer
end

local record_index, count = mr.find_pattern('48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 30 48 8D 71 28 4C 8B F2 8B 5E 1C 48 8B E9 83 EB 01')
assert(count == 1)
local row = mr.call(record_index, 'uint32(pointer, pointer)', projectiles_table, ca_string('wh2_main_hef_bow_arrow'))
```

`record_index` is the game's `DATABASE_TABLE::record_index(table, key)`. It returns the key's row number, or the table's row count when the key is not in the table. `projectiles_table` is the `DATABASE_TABLE` of `projectiles` (see [Game structures](#game-structures)).

### Rules for calls

- Find addresses with `find_pattern` and check that the count is 1. With a wrong address or a wrong signature, the game's code runs on wrong values.

- Lua owns the memory that `alloc` returns and frees it at the next mode switch. Give it only to functions that use it during the call (a key to look up, a buffer to fill). Never give it to a function that keeps it, frees it or reallocates it: a by-value `CA::String`, a string assigned into a game object, a container that takes ownership, a listener registration. The game would free Lua's memory, or keep a pointer that dangles after the mode switch. For anything the game keeps, build it with the game's constructors.

- A crash inside the called function becomes a Lua error: `the called function crashed at <address> (...); the game may be unstable now`. This covers access violations, illegal instructions, the `int3` padding between functions, integer division by zero and similar CPU faults. The game's code stopped halfway, so a lock may still be held or an object may be half changed. Stop calling game functions, and let the player save and restart. C++ exceptions and stack overflows still crash the game.

- Call game functions only from Lua code that the game runs: your script, a listener or a hook callback. Game functions that wait for the loading thread, or take locks the script thread holds, can hang the game.

- Do not call inside a coroutine a game function that runs script events or calls back into Lua. A Lua error in such a callback leaves the coroutine unable to resume ("cannot resume non-suspended coroutine").

- A call that changes the game model desyncs multiplayer unless every client makes it.
- A call costs about 0.3 µs.
- `double` arguments and results carry Lua's float precision: 16777216 + 1 gives 16777216.
- Spaces and tabs between names in the signature are allowed. A trailing comma is an error.
- A call into the middle of an instruction can execute invalid code without raising a fault.

## Hooking game functions

`hook(address, signature, callback)` sends every call the game makes to the function at `address` through `callback`. The signature is the same as for `call`. The callback gets the arguments, converted like `call` results, and returns the result the game sees. `hook_next(address, ...)` runs the rest of the chain with the arguments you give it: the next callback below yours, or the original function when there is none.

This example hooks the game's hash function from the Quick look example and passes every call through unchanged. To change what the game gets, return a different value instead of `hash`.

```lua
local HASH = 'uint32(pointer, uint32)'
local murmur = mr.find_pattern('48 89 5C 24 08 44 8B CA 8B DA 41 C1 E9 02 41 BA ED 5E 54 4A')
mr.hook(murmur, HASH, function(data, length)
	local hash = mr.hook_next(murmur, data, length)
	return hash
end)
-- the game hashes strings very often, so remove the hook when you are done
mr.unhook(murmur)
```

A callback can run code before or after the original, change the arguments, replace the result, or skip the original. An integer result follows the rules for integer arguments of `call`: a typed value, raw bytes, or a whole number that fits the type.

Several mods can hook the same address. The newest callback runs first. Each callback calls `hook_next` to pass the call down, or returns a result without calling it. For new code, `patcher` links (prefix, postfix and around, with a priority and a name) do the same job and keep a failing callback attached. See [Patching with owners](#patching-with-owners).

#### `hook(address: pointer, signature: string, callback: function)`
Adds `callback` on top of the address's chain. The first hook of an address also patches the game's code. An address takes at most 16 callbacks, all with the same signature. A different signature, or the same function twice, is an error.
#### `hook_next(address: pointer, ...): result`
Call it inside a callback of `address`. It runs the next callback down with these arguments, or the original function when yours is the last callback, and returns its result.
#### `unhook(address: pointer, [callback: function])`
Removes that callback. Without `callback` it removes all of them, and the game calls the original function directly again. A second argument that is not a function is an error. This catches `mr.unhook(mr.find_pattern(pattern))`, which passes the match count as a second argument and would otherwise remove nothing. A callback may unhook itself or others while it runs. A callback that is already running finishes, and an unhooked one below it does not run any more. Until the running call returns, unhooked callbacks keep their place among the 16, and `hook` refuses a different signature for the address.
#### `hook_info(address: pointer): table | nil`
`nil` if the address was never hooked, else `{ kind, original, cave, attached, callbacks, calls, other_thread_calls, error }`. `kind` is `'function'` for `hook`, `'site'` for `hook_site` and `'cave'` for `code_cave`. For `kind == 'function'`, `original` is the original function, and calling it with `call` skips every other callback. For a site or a cave it is only a trampoline, a copy of the first instructions followed by a jump back into the game: read bytes from it, but never call it. `cave` exists only for `kind == 'cave'`. It is the address `code_cave` returned, the first byte of your code. The cave stays at that address for the whole game session, so a later game mode finds the cave of an earlier one with `hook_info(address).cave` and can read the data it keeps. `calls` counts how often the hook fired on the script thread. `other_thread_calls` counts the calls from the game's other threads, which skip the callbacks and run the original function. Both are plain numbers, exact up to 16,777,216, and both start again from 0 when a new chain starts. `error` holds the message of the last callback that failed.

memreader Plus hooks four of the game's file reading functions itself once a mod calls `file_edit` (see [Editing game files as they load](#editing-game-files-as-they-load)). Your callbacks on those functions still work. They run first and see the file as it ships, and `hook_next` or `original` then goes through the file edits before the game's function.
#### `hook_site(address: pointer, callback: function)`
Runs `callback(regs)` each time the game reaches the instruction at `address`, which can be in the middle of a function. The callback runs before that instruction, and the game then continues with it and the code after it. `address` must be the start of an instruction. The 5 or more bytes from `address`, up to the end of an instruction, are copied and run from a copy, so none of them may be a `ret` or `jmp`, a `call` may only be the last of them (a thread that is inside the called function when the hook goes in would return into the middle of the patch), and nothing may jump into them: no jump in any part of the function (the cold blocks of a split function count too), and no jump table in the exe or in the function's code. `address` must lie in a loaded module. Plus decodes the function around it and refuses an address when the code before it does not decode up to the address, when the copied bytes run past the end of the function, and when a function without an unwind entry cannot be checked. Otherwise `hook_site` raises an error that starts with `refused:`. Plus does not check a code address that is held as a full pointer in a table, or the address where a C++ `catch` block resumes. Pick a site in the middle of straight code, not at the first instruction after a `try`. A `call` that ends the copied bytes works, but an exception that the called function throws and something above the hooked function catches cannot get through the copy. An address takes at most 16 callbacks. The newest runs first, and each sees what the ones before it wrote. All of them run, and none passes the call down.\
`regs` reads and writes the registers as they are at the instruction, and every write goes back to the CPU when the last callback returns. The 64-bit registers `rax`, `rcx`, `rdx`, `rbx`, `rsp`, `rbp`, `rsi`, `rdi` and `r8` to `r15` read as pointer values and accept a pointer value, a typed integer, a whole number (negative ones too) or 8 raw bytes. Their 32-bit parts `eax` to `r15d` read as `uint32` values, so a register holding 4,294,967,295 comes back exactly. Use `mr.tonumber`, `mr.add` and `mr.eq` on them, because `regs.eax == 5` is never true. A write to one clears the upper half, as the CPU does. A plain number is accepted when it is whole and fits (-2147483648 to 4294967295 for a 32-bit part, up to 2^63 for a 64-bit register), and Lua rounds any number above 16,777,216 itself, so write larger values as `mr.uint32(...)` or `mr.uint64(...)`. `rsp` can be read but not written. `rflags` reads and writes as a number, and a write changes only the status flags and the direction flag. `xmm0` to `xmm5` read and write the low 8 bytes as a double, but the game's Lua numbers are 32-bit floats, so that view keeps about 7 digits. `xmm0q` to `xmm5q` read and write the same 8 bytes exactly, as a `uint64`. `xmm0f` to `xmm5f` read and write the low 4 bytes as a float. A write keeps the rest of the register. Any other name is an error. The registers are valid only while a site callback runs.\
The same rules as for `hook` apply: the callback runs only on the script thread, and a call from another thread goes straight on to the instruction and is counted in `hook_info(address).other_thread_calls`. A callback that raises an error is detached, the writes it made before the error stay, and the later callbacks still run. `unhook(address)` and `unhook(address, callback)` detach site callbacks too. An address holds either a function hook, a site hook or a code cave, and a function hook and a site hook can sit in one function when their copied bytes do not overlap. The callback runs inside whatever the game was doing at that instruction, and it allocates (register values, Lua's garbage collector). Do not put a site in the game's memory allocator, in a region that holds a lock the allocator or the Lua state needs, or in Lua's code: they deadlock or damage memory. Put sites in the game logic, such as a compare or a counter. A site costs about 0.15 µs per call with an empty callback, about 0.25 µs when it reads one register and about 0.5 µs when it reads and writes 32-bit registers.
```lua
local site = mr.add(mr.find_pattern(PATTERN), 12)
mr.hook_site(site, function(regs)
	if mr.tonumber(regs.ecx) > 80 then
		regs.ecx = 80
	end
end)
```
#### `hook_depth(): float`
Returns the number of hook callbacks that are running (0 outside a callback).

### Rules for hooks

- The patch stays for the whole game session, but callbacks last only one game mode. At every mode switch (frontend, campaign, battle) the game closes Lua and every callback is detached. Until a script hooks the address again, the game's calls run the original function directly. Your script must hook again in each mode, just as it registers its listeners again. At most 1000 addresses can be hooked per session, and the file reading functions that `file_edit` hooks count toward them (up to four).

- The hook writes a 5-byte jump over the first instructions of the function. The jump stays after `unhook` and in later game modes. Reads of those bytes return the jump, so read operands there with `read_original`. `patch`, `relocate_field`, `write` and `grow_frame` refuse to change the first instructions of a hooked function, because the game now runs a copy of them.

- Call `hook` from the main code of your script or from a listener, never inside a coroutine. The callback runs on the same Lua thread as the `hook` call. While that thread is suspended, the game's calls skip the callback.

- Do not call the game's script functions inside a callback (`common.*`, `cm:*`, `ModLog`, interface methods). The hooked function often runs while another script function is still in progress. A callback that called `common.get_localised_string` crashed the campaign later, in a `context:character()`, probably because the second script function corrupted the state of the first. Inside a callback, read memory with memreader Plus and use Lua's standard `string.*`, `math.*` and `table.*`. Store the values you need in a variable, and call the game's script functions later from a listener or a timer. A library that calls the game's functions can refuse to run inside a callback with `if mr.hook_depth() > 0 then`.

- Only calls on the script thread reach the callback. Calls from the game's other threads, and every call while no callback is attached, run the original function directly.

- A callback that raises an error is detached, and the call continues with the next callback down, or with the original function and the arguments the game passed. If the callback already passed the call down with `hook_next`, nothing below runs again and the game gets the result that `hook_next` returned. The message stays in `hook_info(address).error` until the chain is empty and a new `hook` call starts a new chain. Returning nothing where the signature has a result counts as an error.

- A crash in a callback crashes the game and, with crash reports on, writes a crash report. This also happens when the hooked function was reached through `call`. A `call` made inside the callback still turns a crash in the code it calls into a Lua error.

- `hook`, `hook_site` and `code_cave` take read-only executable code, in `Warhammer3.exe` or in another DLL. Writable memory, such as the copy-protection region, and the code of memreader Plus are refused with an error that starts with `refused:`.

- Every hooked call on the script thread runs your Lua. A hook whose callback returns without calling `hook_next` costs about 0.4 µs per call. With `hook_next` down to the original it costs about 0.5 to 0.75 µs, and each further `hook_next` level adds about 0.3 to 0.4 µs. Hooking a function the game calls thousands of times per frame slows the game down. Check how often a hook fired with `hook_info(address).calls`.

- Do not hook the functions of the Lua runtime or the allocator Lua uses, because the callback itself runs Lua. Do not hook functions that raise Lua errors, such as script bindings: the error jumps past the hook and leaves it in a broken state. `__vectorcall` functions are not supported, because the hook does not save all the registers they use. MinHook refuses functions shorter than 5 bytes.

- A hook that changes the game model desyncs multiplayer unless every client has it.

## Changing game data

These functions change memory the game owns. The game frees what it owns with its allocator, so a block it keeps must come from that allocator and not from `alloc`.

A function here that takes one address (`patch`, `grow_frame`, `game_free`, the `map_*` functions, and also `call`, `hook` and `function_start`) takes a pointer value or exactly 8 raw bytes. Any other string is an argument error. Functions that take a pointer and an offset, like the reads, accept the same arguments as the reads.

```lua
local mr = memreader_plus
local site = mr.find_pattern('B8 ?? 00 00 00 C3') -- check the count is 1 first
local old = mr.patch(site, '\184\1\0\0\0', '\184\2\0\0\0') -- mov eax, 1 becomes mov eax, 2
local entry = mr.vector_insert(owner, 0x40, 8, 3, mr.read(new_pointer, 0, 8)) -- new third element of a pointer vector
mr.string_set(row, 0x10, 'my_new_key')
```

#### `game_alloc(size: float): pointer`
Returns `size` zeroed bytes from the game's heap, 1 byte to 64 MiB. Free the block with `game_free`, unless the game keeps it and frees it later.
#### `game_free(pointer, [defer: boolean])`
Gives a `game_alloc` block, or any block the game allocated, back to the game's heap. With `defer = true` the block stays valid until the next mode switch, for memory another part of the game may still read.
#### `patch(address: pointer, expected: string, bytes: string): string | nil, string`
Writes `bytes` at `address` when the bytes there equal `expected`, and returns the old bytes. When `bytes` are already there, it writes nothing and returns them, so a script can run again after a mode switch. Memory that holds neither is left alone, and the result is `nil` and the bytes found there. Both strings must have the same length, 1 to 4096 bytes, and the address must be inside `Warhammer3.exe`. Code and read-only pages are made writable for the write and get their old protection back afterwards.\
A site in the first instructions of a function that memreader Plus has hooked counts as holding other bytes, even when they equal `expected`: the result is `nil` and the bytes found there, and nothing is written. The game runs those instructions from the hook's copy, so a patch there would never run. Patch the function before anything hooks it.\
When your script patched a site before the hook and the site overlaps the hook's 5-byte jump, the hook wrote its jump over your bytes. A second call then gives `nil` and the jump bytes, while the game still runs your change from the hook's copy. A site that lies wholly after those 5 bytes, inside the copied instructions, still holds your bytes, and the call returns them as done.\
Each refused site also adds a line to `memreader_plus_refused.txt`, next to memreader Plus's DLL in the game folder, with the address and the script line that called `patch` or `relocate_field`. A refused `write` also adds a line to this file. The file starts empty in each game session. A line already in it is not written again, and once it holds 32 different lines nothing more is added.
#### `vector_reserve(pointer, offset, stride: float, capacity: float)`
Makes the CA vector at `pointer + offset` hold at least `capacity` elements of `stride` bytes without growing again.
#### `vector_insert(pointer, offset, stride: float, position: float, [bytes: string]): pointer`
Inserts one element at `position` (1 to size + 1, the same numbering as `read_vector`), moves the later ones up and returns the new element's address. `bytes` must be exactly `stride` bytes. Without `bytes` the element is zeroed.
#### `vector_erase(pointer, offset, stride: float, position: float, [count: float])`
Removes `count` elements (default 1) from `position` on and moves the later ones down. The freed slots at the end are zeroed.
#### `string_set(pointer, offset, text: string)`
#### `unistring_set(pointer, offset, text: string)`
Replaces the `CA::String` or `CA::UniString` at `pointer + offset` with `text`, built by the game's string code, and frees the old text. `unistring_set` takes UTF-8 text and refuses text that is not valid UTF-8. Text with a zero byte, or a field that does not hold a CA string, is an error.
#### `relocate_field(sites: table): true | nil, float`
Applies a list of byte patches as one unit. Each site is a table `{address, expected, bytes}` with the same meaning as `patch`. Every site is checked first. When one holds neither its `expected` nor its `bytes`, nothing is written and the result is `nil` and that site's number. When all sites hold `expected` or are already patched, every unpatched one is written and the result is `true`. Each site has the limits of `patch`, and an error names the site by its number (`site 2: ...`). Use it to move a struct field or grow an array across several code sites, so a build the patches do not fit leaves the game untouched. A site in the first instructions of a hooked function gives `nil` and its number, the same way it does in `patch`.
#### `grow_frame(address: pointer, by: float): true | nil, string`
Makes the stack frame of the game function that holds `address` larger by `by` bytes, a multiple of 16 from 16 to 1 MiB (1,048,576). The new space sits between the function's locals and the registers it saves, so a local array in that function can hold more items. Every `rsp`-based slot above the old frame, the `sub rsp` and `add rsp` sizes, the frame-pointer set-up and the function's unwind info move with it, so exceptions and crash reports still walk through the function. When other functions share the same unwind info, the function gets a private copy in the free space after the exe's function table. A second call for the same function does nothing and returns `true`. When the function has a shape `grow_frame` cannot handle safely (a frame register in the unwind info, an 8-bit offset that would need a longer instruction, an exception handler on shared unwind info), nothing is written and the result is `nil` and the reason. A function that memreader Plus has hooked anywhere in its code, in this game mode or an earlier one, gives `nil` and `'the function is hooked'`, so grow the frame before anything hooks the function. A function that `grow_frame` grew before it was hooked still gives `true` on a later call. Call `commit_stack` first when the new frame is large.
#### `commit_stack([keep: float]): boolean`
Commits the current thread's stack down to `keep` bytes above its limit (default `0x3000`), so a larger stack frame installed by a patch does not hit an uncommitted page. The lowest committed page becomes the stack's guard page again, so a stack overflow on that thread is still reported as one. `keep` must be at least one page (4096 bytes). Returns whether the commit succeeded. A stack too small to keep `keep` bytes and one more page is an error.
#### `code_cave(address: pointer, bytes: string): pointer`
Puts machine code into the game at `address`. The `bytes` are copied to new executable memory, and the first instructions at `address` are replaced by a jump to them. When the code in `bytes` ends, it falls through into a copy of those first instructions and then back into the game. The code must keep every register and flag the game still needs, and it runs on whichever thread reaches `address`. Returns the address of the cave, the same one `hook_info(address).cave` gives later. `address` follows the rules of `hook_site`, including the `refused:` checks, and an address with a cave takes no `hook`, `hook_site` or second cave. `hook_info(address).kind` is `'cave'`, and the patch stays for the game session. A crash report names the cave's bytes as `Plus code cave for ...`, but it cannot walk the stack through them, so the frames above the cave may be missing or wrong.
#### `assemble(text: string, [address: pointer], [values: table]): string, string, table, float | nil, string`
Assembles x64 code written in Intel syntax for the address `address` (default `0x10000`) and returns the bytes, a listing, a table of fields and the size of the code part. Nothing is written into the game. `handle:cave` and site tables use the same assembler.

Write one instruction per line. `;` or `//` starts a comment and `name:` is a label. Mnemonics and registers use the usual Intel names (`je`, `jz`, `cmova`, `movss xmm0, dword ptr [rsp+0x44]`), in any case. A memory operand needs `byte ptr`, `word ptr`, `dword ptr` or `qword ptr` only when the other operands leave its size open, as in `cmp dword ptr [r8], 0`. Numbers are decimal, `0x1F` or `1Fh`. A number with a point, such as `100.0`, is a float: 32 bits next to a 32-bit operand or in `dd`, 64 bits next to a 64-bit operand or in `dq`. A number written for an operand of 32 bits or less is taken as written, so `mov eax, 0xFFFFFFFF` works. `add rax, 0x80000000` is an error, because the CPU would extend that number with its sign. The CPU does the same with a short field: `add eax, {x:1}` with 200 adds -56, and `mov rax, {x:4}` with `0xFFFFFFFF` loads -1, so give a field the operand's full width when its value can go above 127 or `0x7FFFFFFF`. A float such as `mov eax, 1.5` loads the float's bits. `xchg eax, eax` becomes the one-byte `nop`, which leaves the upper half of `rax` alone. Write `mov eax, eax` to clear it.

`db`, `dw`, `dd` and `dq` write data. `align 16` pads up to the next multiple of 16: with `nop` instructions in the code, so the code can run through the padding, and with zero bytes in the data. Lines after `.data` go behind the jump back into the game, so the code can read constants there with `[rip + label]`.

A jump to a label takes the 2-byte form when the label is in reach and the long form when it is not. `short` or `near` before the label forces one form. A jump or call to a number or a value always takes the 5-byte form, counted from the address of that instruction, and a target more than 2 GB away is an error.

`values` fills the placeholders of the text. `{name:4}` is a field of exactly 4 bytes (or 1, 2 or 8) that keeps its offset in the code, so `cave_value` can read it back later. `{name}` is a plain value that the instruction may encode in fewer bytes. A value is a whole number, a pointer or a string of 1, 2, 4 or 8 bytes. A string of 1 or 2 bytes counts as unsigned and a string of 4 bytes as signed. A plain number must stay in the range a hex template of a site entry takes: -128 to 255 for `{name:1}`, -32768 to 65535 for `{name:2}`, -16777215 to 16777215 for `{name:4}` and `{name}`, and 0 to 16777215 for `{name:8}`. Anything else, such as -1 or 2^25 in an 8-byte field, is an error, because a Lua number that large is no longer exact and an address in a field has to be. Pass a pointer, a typed value or bytes instead. `memreader_plus.slot_fits(number, [size])` answers whether a plain number may fill a field of that size (no size: a `{name}` value).

The table of fields has one entry per field, `{ name, offset, size, line, given }`. With `true` as a fourth argument, a field without a value becomes zero bytes with `given = false` instead of an error. An error answers `nil` and `asm:<line>:<column>: <what>`, as in `asm:2:1: unknown mnemonic 'mulls'`. The text may be 256 KB long and the cave 4096 bytes, data included.
#### `disassemble(address: pointer, [count: float]): string`
Returns `count` instructions from `address` in Intel syntax, one line each with the address, the bytes and the instruction. `count` is 1 when left out and at most 1024. Where a hook or patch changed the bytes, it shows the original ones. It stops at bytes it can't read or decode, and its last line says which.
#### `hop_slots(): float`
Returns how many 14-byte runs of `int3` padding in the exe are still free for far-reach stubs. A hook that falls back to far memory takes one. The game's exe has about 10,700 of them.
#### `map_find_key(map: pointer, key: string): pointer | nil`
Looks `key` up in the `CA_STD::UNORDERED` hash map at `map` and returns its node, or `nil`. The map must have `CA::String` keys, like the key map of a DB table (`DATABASE_TABLE` +0x28). The lookup hashes the key and walks one bucket, the same way the game does. Keys are compared byte for byte, so case matters. In all three `map_*` functions a key is at most 4096 bytes long and has no zero byte.
#### `map_add_key(map: pointer, key: string, index: float, [source: pointer]): pointer, boolean`
Adds `key` to a DB key map through the game's insert function and returns the node and `true`. The new node maps the key to row `index` (0 to 16,777,215) and holds `source` at +0x28 (the pack the row came from, NULL when left out). If the key is already there, nothing changes, and the result is the existing node and `false`. The game grows the bucket array when the map gets too full. Use it only on DB key maps: the game's insert builds nodes of that shape (a key, a row number and a source pointer).
#### `map_remove_key(map: pointer, key: string): boolean`
Removes `key` from a map with `CA::String` keys and returns `true`, or `false` when the key is not there. The key text is freed at once, and the node at the next mode switch.
#### `list_insert(pointer, offset, position: float, bytes: string): pointer`
Inserts a node holding `bytes` (1 to 4096 bytes) into the `CA_STD::LIST` at `pointer + offset`, at `position` (1 to size + 1, the same numbering as `read_list`), and returns the new node. The node comes from the game's heap, with the value at +0x10.
#### `list_erase(pointer, offset, position: float, [count: float])`
Removes `count` nodes (default 1) from `position` on. Each node's memory is freed at the next mode switch. Anything the value points to, such as the text of a CA string in it, is not freed. Before it changes anything, `list_erase` checks the back links of the nodes before `position`, and refuses the list when one does not match. The nodes from `position` on are not checked.

### Rules for changing game data

- A vector that grows gets a new buffer from the game's heap. The old buffer goes back to the game's heap at the next mode switch, which keeps it valid for code that is still reading it. So grow only vectors whose data came from the game's heap: data the game allocated, or a `game_alloc` block. Pointers you or the game kept to elements of the old buffer still point into the old buffer.

- Insert and erase move elements by copying their bytes. That is safe for numbers, pointers and structs of plain values. Do not use them on vectors whose elements are pointed to from elsewhere, or that point into themselves.

- The stride is 1 to 4096 bytes. A vector whose size is above its capacity, or whose data pointer is NULL while it has elements, is refused with `not a CA vector`.

- Change a structure only while the game is not using it on another thread, for example from a listener on the script thread.

- Any of these changes desyncs multiplayer unless every client makes the same change at the same time.

- A key added to a DB key map exists only until the game exits. A save that refers to that key loads only when the key exists again before the load, so add keys in the frontend, before any campaign loads.

## Patching with owners

`memreader_plus.patcher(owner)` gives your mod a handle. Everything you hook, patch or write through the handle is recorded under your mod's name and the name you give each change. Crash reports list the changes by mod and by name, and two mods can't write over each other's bytes. A callback that raises an error stays attached instead of being detached. Several mods can stack callbacks on one function in an order you control with a priority. A group of byte writes goes in as one batch that leaves no patch half applied.

`hook`, `hook_site`, `patch` and the other plain functions keep working as before, and this section is the way to write new mod code.

```lua
local mr = _G.memreader_plus
local p = assert(mr.patcher('my_army_mod')) -- one handle per mod, the same one in every file

-- a target table finds the address for you: the pattern must match exactly once
-- and the bytes at the match must start with 'expect', or you get nil and the reason
local limit = {
	pattern = '80 B9 ?? ?? ?? ?? ?? 73 ?? 48 8B 81 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? 48 8B 81 ?? ?? ?? ?? B9 ?? ?? ?? ?? 8B 80 ?? ?? ?? ?? 3B C1 0F 47 C1 C3 B8 ?? ?? ?? ?? C3',
	expect = '80 B9',
}

-- postfix: runs after the game function, sees the result and may replace it
-- 'raise_limit' is the name of this link, and priority 0 is the default
assert(p:postfix(limit, 'uint32(pointer)', 'raise_limit', function(call, result, faction)
	return math.max(mr.tonumber(result), 30)
end, 0))

-- prefix: runs before the game function and may change an argument or skip the function
-- p:prefix(limit, 'uint32(pointer)', 'watch_limit', function(call, faction) call:set(1, faction) end)

-- around: you call the game function yourself with game(...)
-- p:around(limit, 'uint32(pointer)', 'wrap_limit', function(game, faction) return game(faction) end)

-- an owned patch: the second name is yours, the bytes must be the expected ones
local ok, why = p:patch('stronger_start', { pattern = '48 83 EC 28 B8 01 00 00 00', at = 4, expect = 'B8 01' }, '\184\1\0\0\0', '\184\2\0\0\0')
if not ok then out('stronger_start: ' .. tostring(why)) end

-- take a link back out, or everything the handle can take back
p:remove('raise_limit')
p:remove_all()
```

The patterns above are examples. Real ones come from a search you run for code that matches once, as in [Calling game functions](#calling-game-functions).

### Handles, names and limits

An owner is the key of your mod, 1 to 63 letters, digits or underscores. A name identifies one change of that owner, 1 to 47 letters, digits or underscores. It is unique per owner across links, patches, caves and every other change. Asking for the same name again with the same arguments does nothing and answers `true`, so a script can run its install code again in every game mode, while the same name with arguments that describe a different change answers `nil, 'the name is already used for a different change'`.

Every method returns `true`, a value, or `nil` and the reason. A wrong argument type, or a signature text that can't be parsed, raises a Lua error.

The registry behind the handles lives for the whole game session and survives mode switches. It has room for 256 owners, 8192 named changes, 32,768 claimed byte ranges and 1 MB of saved original bytes. Most tables start smaller and grow when a change needs the room. A change that doesn't fit, or that needs more memory than Windows gives, answers `nil, 'full'` and writes nothing. [`capacity`](#capacity-table) shows how much of each table is in use.

Links (prefix, postfix, around and site callbacks) are Lua functions, so they last one game mode, as `hook` callbacks do. Attach them again in each mode. Patches, caves, frames and relocations stay in the game's code for the session, and calling their method again in a later mode finds them and does nothing.

#### `patcher(owner: string): handle | nil, string`
Returns the handle of `owner`. The same owner gives the same handle in a game mode. A bad owner name gives `nil` and the reason, and so does a 257th owner (`at most 256 owners per game session`). On a memreader Plus too old to have the function, `patcher` is `nil`, so a mod can test for it before it uses the handle.
#### `handle:owner(): string`
Returns the owner name that `patch_list` and the crash reports show.

### Prefix, postfix and around

```lua
p:prefix(at, signature, name, fn, [priority], [when])   -- fn(call, a1, ..., an)
p:postfix(at, signature, name, fn, [priority], [when])  -- fn(call, result, a1, ..., an) -> nil keeps the result
p:around(at, signature, name, fn, [priority], [when])   -- fn(game, a1, ..., an) -> result
```

All three put a link on the function at `at`. `at` is a pointer, or a target table (below). The signature is the one `call` and `hook` use, and arguments reach `fn` converted the same way. `priority` is a whole number from -1000 to 1000, 0 when left out. `when` can be left out too, see [Link filter](#link-filter).

The links of one call run in three steps, on the script thread:

1. The prefixes run. A prefix may change an argument with `call:set` or skip the game function with `call:skip`.
2. The arounds run, and the game function at the bottom, unless a prefix skipped them. An around calls the next one down with `game(...)`, and the last one calls the game function.
3. The postfixes run. Every postfix runs on every call, also when a prefix or an around skipped the game function. Each one sees the result so far and the arguments as the prefixes left them.

#### The order of links

If you know the C# library Harmony, the order is the same as its. In each of the three lists the link with the highest `priority` runs first. Links with the same priority run in the order they were added. The outermost around is the one with the highest priority, so it sees the arguments first and the result last. The postfixes run highest first too, so the postfix with the lowest priority has the last word on the result. Replacing a link (the same name with another function, priority or signature) counts as adding a new one, so it moves behind the links of the same priority that were added before.

The callbacks you added with `hook` count as one group of arounds with priority 0. They run newest first among themselves, as they always did, and `hook_next` and `game(...)` walk the same list.

#### The `call` object
The first argument of a prefix and a postfix, and the `game` argument of an around, are all the same object. It is reused for every call, so keep nothing from it. A method or field used after the link call that received it has returned, for example a `call` stored in a variable, raises `call object used after its call returned`.

- `call:set(i, value)` sets argument `i` (1 to the number of arguments) for the links below and for the game function. It works only in a prefix, and it takes effect when that prefix returns without an error.
- `call:skip([result])` skips the arounds and the game function. It works only in a prefix, and the result is required when the signature has one. No lower prefix runs after a skip.
- `call:original(...)` calls the game function directly with the arguments you give it, without any link. It is guarded like `call`.
- `call.skipped` is `nil`, or `owner/name` of the link that skipped the function (`hook` for a `hook` callback).
- `call.site` is the name of the running link, and `call.depth` is the same number as `hook_depth()`.
- `game(...)` in an around passes the call down with the arguments you give, which must be all of the signature's arguments. `game()` with none passes the arguments this around received. An around may call `game` several times. An around that returns without calling `game` skips the function, and its link counts the skip.

A postfix returns `nil` to keep the result, or a value to replace it. The value of a prefix is ignored. An around returns the result, and returning nothing where the signature has a result is an error. Numbers that go through `game(a, b)` or a returned value are Lua numbers, so a `double` there keeps only 24 bits of precision. `game()` and a prefix that changes nothing keep the exact bits.

Plus calls the game function itself from a copy of the registers and stack the game passed, with only the arguments named in the signature replaced. Name every argument that your links read or change. Name the others too when you can (`this`, a hidden result buffer), because a link can't read or set an argument that is not in the signature, although an argument left out still reaches the game function unchanged.

An address takes one signature. The first link, or `hook` callback, sets it, and a link with another signature answers `nil, 'signature differs from <owner>/<name>'` (`hook` for a `hook` callback). An address holds at most 32 links and `hook` callbacks together, of which at most 16 are `hook` callbacks. Over that it answers `nil, 'at most 32 links on this address'`. A link added during a call first runs in the next call, and a removed link still finishes the call it is in.

#### Errors in links
A link that raises an error stays attached. The call goes on without what that link would have done:

| Link that raised | What happens |
|---|---|
| Prefix | Its `call:set` and `call:skip` are dropped, and the next prefix runs |
| Around that raised before `game` | The call goes on into the arounds below, as if the link was not there |
| Around that raised after `game` | The result of its last `game` call stands |
| Postfix | The result stays as it was |

Each link counts its calls, skips and errors, and keeps the text of its first error (`p:info` and `patch_info` show them). The first error of each link in a game mode is written once to the script log as `[memreader Plus] my_mod/raise_limit (postfix): <error>`. The line is written when your script next calls a patcher method, `patch_list` or `patch_info`, or within about 5 seconds, never from inside a callback. `p:remove(name)` takes a link that keeps failing out.

A link that has failed may have done half of its work before the error, and it runs again on the next call. If it changes state, restore the state with `pcall` the way you would in any callback.

#### Target tables
Wherever a method takes an address `at`, it also takes `{ pattern = '...', at = offset, expect = '...' }`. The pattern, in the `find_pattern` format, must match exactly once. `at` is a whole offset from the start of the match, 0 when left out. `expect` is hex bytes and `??` separated by spaces. It is compared with the bytes at the address as they were before any hook or patch, and it may be shorter than the change. The result is the same as with `find_pattern` and a check you write, and the search uses the cache of `find_patterns`. A failure answers `nil` and one of these texts:

- `pattern found 0 times` or `pattern found 2 times` (any count other than 1)
- `bad pattern: hex bytes and ?? separated by spaces, starting with a byte`
- `unexpected bytes`
- `a target table needs a pattern string`, `at must be a whole number`, `expect must be hex bytes and ?? separated by spaces`

Other threads never reach links. A call that comes on a thread other than the script thread runs the game function with no prefix, around or postfix, and `patch_info(at).other_thread_calls` counts it. When the fix must hold on every thread, use `p:patch`, `p:set` or `p:cave`.

Do not call the game's script functions inside a link, for the reasons given under [Rules for hooks](#rules-for-hooks). A skip also skips whatever else the game function does, so run the function with `game` or `call:original` when you can, and change the one value that is wrong.

#### Link filter
A link on a function that the game calls millions of times in a turn can ask Plus to check a condition first and skip Lua for every call that fails it. The filter is the `when` table, the argument after `priority` in `prefix`, `postfix` and `around`:

```lua
local factions = mr.pointer_set()
factions:fill({ faction_a, faction_b }) -- pointers of the factions that need the link
p:around(at, 'void(pointer, pointer, pointer, int32, uint8)', 'scale_effects', fn, nil, { arg = 2, reads = { 0x10 }, set = factions })
```

`arg` is the position of a `pointer`, `int64` or `uint64` argument in the signature. `reads` is a list of up to 4 whole offsets from -16777215 to 16777215. `size` is `8` (the default) or `4`. Plus starts with the argument, follows each offset in turn (each step reads 8 bytes at the current key plus the offset, except the last read when `size` is `4`, which reads 4 bytes and extends them with zeros to 64 bits), and runs the link only when the final key is in the set. When `reads` is empty and `size` is `4`, `arg` may also name an `int32` or `uint32` argument. Before each read, Plus checks the key and the key plus the offset. If either is 0 or outside the range of user memory, Plus skips the read and the call does not pass. The final key is not read, so it only has to be in the set, and 0 never is. The test uses the arguments the game passed, before any `call:set`.

`when` can also be a list of up to 2 condition tables, `{ { arg = 1, reads = { 0x10 }, set = a }, { arg = 2, size = 4, set = b } }`. Every condition in the list must pass. `memreader_plus.supports.link_when_and` is `true` on a Plus that takes a list and `size = 4`.

When no link of an address passes, the game function runs without any Lua and without a count in `hook_info`. Links without a `when`, and `hook` callbacks, are never filtered, so an address that holds one still enters Lua on every call.

`mr.pointer_set()` returns an empty set. `set:fill(list)` replaces the whole content with up to 262,144 values and returns `true`, or `nil` and the reason, leaving the set as it was. Each value can be a pointer, `int64`, `uint64`, `int32`, `uint32`, or a whole number from 1 to 16,777,215 (an `int32` is stored as its 32 unsigned bits, matching a `size = 4` read). `set:fill(true)` makes every key except 0 a member, and `set:fill({})` empties the set. `set:count()` returns the number of members, or `'all'` after `fill(true)`. Fill the set from state that every player's game shares, such as the first tick or an agreed option, never from a UI event or the local faction, because pointer values differ between machines and the choice of members must not.

If a read faults, Plus switches the filter off for that link until the next game mode. The link stays attached and its `errors` goes up by one, and every later call counts as not passing. `p:info(name)` and `patch_list` show `filtered` (calls that did not pass) and `when`. For one condition, `when` is `{ arg, reads, size, members = number | 'all', off = text | nil }` (`size` appears when it is `4`). For two conditions, `when` is a list of two `{ arg, reads, size, members }` tables, with `off` on the list when a read faulted. An older Plus ignores `when` and runs the link on every call, so keep the link correct without the filter.

### Changing code under an owner

```lua
p:patch(name, at, expected, bytes)             -- true | nil, why [, bytes found]
p:set(name, at, size, number, low, high)       -- true | nil, why
p:cave(name, at, bytes)                        -- the cave's pointer | nil, why
p:frame(name, at, grow)                        -- true | nil, why
p:relocate(name, sites)                        -- true | nil, why
p:site(name, at, fn, [priority])               -- true | nil, why
p:mem(name, size)                              -- the block's pointer | nil, why
p:proc(name, spec)                             -- the proc's pointer | nil, why
```

#### `handle:patch(name: string, at, expected: string, bytes: string): true | nil, string [, string]`
Like `patch`, with a name and an owner. It writes `bytes` when the bytes at `at` equal `expected`, and keeps the old bytes so that `remove` can put them back. When the bytes already equal the new ones and not the expected ones, it answers `nil, 'unexpected bytes'`, because those bytes are not yours to take back. The third result is the bytes found. The limits of `patch` apply: 1 to 4096 bytes inside `Warhammer3.exe`.
#### `handle:set(name: string, at, size: float, number: float, low: float, high: float): true | nil, string`
Writes a whole number into a field of 1 byte (0 to 255) or 4 bytes (-16777215 to 16777215). The first call needs the current value to lie between `low` and `high`. Later calls write a new number as long as the bytes are the ones you wrote last. If something else changed them the answer is `nil, 'the bytes were changed by something else'`.
#### `handle:cave(name: string, at, code: string | table): pointer | nil, string`
Like `code_cave`, with a name and an owner. It returns the cave's address. A repeated call with the same code returns the same address.

`code` can also be a table with assembly text, `{ asm = text, values = {...}, source = 'script/my_mod/caves/tick.asm', bytes = hex_bytes, echo = false }`, where only `asm` is required. Plus assembles the text at the address of the cave (see `assemble`), so `call {target}` to a game function and `[rip + label]` work. Plus first tries memory within about 1.75 GB of `at` and sets aside room for 64 caves next to the game's code when it loads. When no free memory is that close, for example when a player continues a campaign without visiting the main menu, Plus falls back to a pooled 64 KB block anywhere in memory (`memreader_plus.supports.far_caves` is `true`). Code that uses only local labels and `[rip + label]` data works there. If the text has a `call` or `jmp` to an external address more than 2 GB away, the call answers `nil` with an `out of rel32 reach of the cave` error that notes the far fallback. `source` names the text in errors and in the listing, and defaults to `asm`. The assembled code must equal `bytes` if you pass them, or the call answers `nil, 'asm and bytes differ at +0x12'`.

An error in the text answers `nil` and `<source>:<line>:<column>: <what>`, and nothing is written. After a new cave goes in, Plus writes its listing once through `set_log`, starting with the owner in brackets, unless `echo` is `false`. `hook_info(at).listing` returns the same text. `memreader_plus.supports.cave_asm` is `true` on a Plus that takes the table. An older Plus raises an error for it.
#### `handle:frame(name: string, at, grow: float): true | nil, string`
Like `grow_frame`. A function that a plain `grow_frame` call already grew answers `nil, 'grown by <n> already'`, and one that another change holds answers `nil, 'held by <owner>/<name>'`.
#### `handle:relocate(name: string, sites: table): true | nil, string`
Like `relocate_field`: the sites are `{ address, expected, bytes }`, where the address may be a target table. A relocation takes 1 to 1024 sites and checks all of them before it writes the first. An error says which site failed, as `site 3: ...`. The other threads are stopped while the sites are written, and if one write fails the earlier ones are put back.
#### `handle:site(name: string, at, fn: function, [priority: float]): true | nil, string`
Like `hook_site`, with a name and an owner: `fn(regs)` runs at the instruction at `at`. `priority` is stored and shown by `p:info`, and it does not change the order, because every callback of a site runs, newest first.
#### `handle:mem(name: string, size: float | int): pointer | nil, string`
Allocates `size` zeroed readable and writable bytes (1 byte to 64 MiB, accepted as a whole number or a typed integer) that stay at the same address for the whole game session. Calling it again in a later mode with the same name and size returns the same pointer. Passing a different size for an existing name answers `nil, 'the name is already used for a different change'`. `p:info(name)` shows `kind = 'mem'`, `state = 'stays'` and `size`. `memreader_plus.supports.mem` is `true` on a Plus that has it.
#### `handle:proc(name: string, spec: table): pointer | nil, string`
Assembles a standalone x64 procedure from the same `{ asm, values, source, bytes, echo }` table as an asm cave, without patching a site or appending a jump back, marks its memory executable and read only, and returns its address. You can invoke it with `call` or `call_locked`, or pass its address into game code. Plus tries memory near `Warhammer3.exe` first and falls back to far memory when none is free near the exe. Calling it again with the same assembled bytes returns the same pointer, and at most 256 procs can exist per game session (`at most 256 procs per game session`). `p:info(name)` shows `kind = 'proc'`, `state = 'stays'` and `listing`. A crash inside a proc names it in crash reports as `Plus proc <owner>/<name>, +0x<offset>`, with the source line when available. `memreader_plus.supports.proc` is `true` on a Plus that has it.

Two things hold for all of these. A byte range that one change replaced is claimed. Another change over the same range, from the same owner or another, answers `nil, 'held by <owner>/<name>'` and writes nothing. A site only collides with a claim on the bytes it replaces, and sites can share an address. The first instructions of a function that is hooked run from the hook's copy, so a change there answers `nil` and `refused: the first bytes of a hooked function run from the hook's copy, so a change there would never run`.

#### Removing

#### `handle:remove(name: string): true | nil, string`
Takes one change back. A patch or a set puts the saved bytes back, if the bytes there are still the ones you wrote. A link or a site is detached. A row is taken out of its table. A cave, a frame, a relocation, a `mem` block and a `proc` can't be taken back, and the answer is `nil, 'stays for the session'`. An unknown name answers `nil, 'unknown name'`.
#### `handle:remove_all(): true | nil, string, removed: float, stays: float`
Removes everything of the handle's owner that can be taken back. It returns `true`, the number removed and the number that stay. When a change could not be put back it returns `nil`, the reason and the two numbers.

### Adding rows to a game table

```lua
local record, row = p:row(name, table, template, key, [edits]) -- the new record and its row number | nil, why
```

#### `handle:row(name: string, table: pointer, template: pointer, key: string, [edits: table]): pointer, float | nil, string`
Adds one row to a loaded database table, recorded under your mod's name so that `remove` takes it out again. `table` is the game's table object and `template` is a pointer to an existing row of that table. `key` is the text the game builds for the key of the row, 1 to 255 bytes. The new row is a copy of the template, and `edits` changes bytes in the copy. It is a table from an offset to a typed value or a string, for example `{ [0x18] = source_row }`, with at most 128 entries, no offset below 8 (the first 8 bytes are the row's vtable) and no overlaps.

Plus allocates the row with the game's allocator, puts it at the end of the table's list of rows and adds `key` to the table's key map. It returns the pointer to the row and the row number, which counts from 0. The same call again returns the same row, and the same name with other arguments answers `nil, 'the name is already used for a different change'`. `p:info(name)` and `patch_list` show `kind = 'row'`, `state` (`ours`, or `missing` when the row is not in the table any more), `table`, `key` and `row`.

The copy shares whatever the template points to. Use `row` for rows made of numbers and pointers to other rows. A row that owns text or a list would share it with the template.

A refusal answers `nil` and the reason: `not a database table`, `the template is not a row of this table`, `key exists`, `the key must be 1 to 255 bytes without a zero byte`, an edit message such as `edits overlap` or `at most 128 edits`, or `full` after 4096 rows from all mods together.

Add rows before the game reads the table. A table that the game copies when a battle loads needs its rows before that battle loads. The rows stay until you remove them, also across mode switches, and `p:remove(name)` works from any mode. Taking a row out removes its key and the row from the end of the list, so it works only for the last row of its table. If another mod added a row after yours, the answer is `nil, 'rows were added after it'`, and the remove works once that row is gone. `remove_all` takes an owner's rows out newest first. Every player needs the same rows when a multiplayer battle loads, and Plus does not check that.

### Batches

```lua
local ok, why, left = p:batch({
	{ 'patch', 'mark_a', { pattern = PATTERN_A, at = 3, expect = '01 00' }, '\1\0', '\2\0' },
	{ 'set', 'limit', { pattern = PATTERN_B, at = 9, expect = '?? 00' }, 1, 20, 1, 200 },
	{ 'cave', 'bar_cave', { pattern = PATTERN_C }, CAVE_BYTES },
	{ 'frame', 'planner', { pattern = PATTERN_D }, 0x360 },
	{ 'relocate', 'fields', SITES },
})
if not ok then out('install failed: ' .. why) end
```

#### `handle:batch(steps: table): true, microseconds | nil, string [, table]`
Each step is `{ kind, name, ... }` with the arguments of the method of the same name. The kinds are `patch`, `set`, `cave`, `frame` and `relocate`. A batch takes at most 1024 steps, with at most 5 arguments after the name, 2048 writes and 512 KB of bytes. A batch stops the game's other threads for about 3 to 4 ms on a desktop PC with game build 9.0.4.0, for one write or for 2048 one-byte writes spread over the game's code. The whole call takes longer, about 0.2 to 0.6 ms for each 4 KB page of code the batch writes to (30 ms for those 2048 writes, which sat on 143 pages), so keep big batches for load time. A step with a wrong argument type raises an error.

On success it returns `true` and the number of microseconds the game's other threads were stopped for the writes (0 when nothing was written). On failure it returns `nil` and a reason. The reason of a failing step starts with its name, as `limit: unexpected bytes`. A bad list gives `step 3: unknown kind`, `no steps`, `at most 1024 steps` or a similar text. Other reasons are `full`, `a thread is inside <owner>/<name>` and `not from inside a hooked call`. The third result is a table with the names of the caves and frames that this call made before it failed.

The batch works in three steps:

1. It checks every step the way its method would, and the steps against each other. Two steps over the same bytes give `<name>: overlaps <other> in this batch`. A refusal here writes nothing.
2. It makes the caves and frames, in list order. If one of them fails, the ones made before it stay in the game. They are owned, they are named in the third result, and `patch_list` shows them with the state `stays`.
3. It stops the game's other threads, checks the bytes once more, and writes all patches, sets and relocations together. If one write fails, every write of the batch is put back and the threads run again.

A failed batch leaves none of its patches, sets or relocations written. It can leave caves and frames, and it names them. It does not promise that no byte changed.

A cave goes live in step 2, before the batch's patches exist, and stays live if they fail. Write a cave of a batch so that it is safe with none of the batch's patches written. A batch does not return the cave's pointer. Call `p:cave` with the same arguments afterwards to get it.

A single `p:relocate` runs as a batch of one.

One batch runs at a time. Code that runs while a batch works, such as a `__index` on a cave table or your `set_log` function, gets `nil, 'a batch is already running'` from `p:batch` and from every handle method that changes something. The same answer comes while a single `p:cave` reads its table.

If a thread is inside a range that is about to be written, the batch lets the thread go, waits 1 ms and checks again, up to 8 times, and then answers `a thread is inside <owner>/<name>` with nothing written. For `frame` and `relocate` the check covers the whole function that holds the site, including any function above it on the stack of a stopped thread. A function the game runs all the time may refuse every time. Install frames and relocations at load, before the code runs. They can't be installed from inside a link, site or `hook` callback (`not from inside a hooked call`), because that thread can't be stopped and its stack may hold a return into the function.

### Declared sites

A table of sites describes the patterns, the bytes that must be there and the change in plain data, so a mod keeps its game addresses in one file. It survives game patches the way patterns do, and a site that is not found turns off only the feature that needs it.

```lua
local native = p:sites({
	{ name = 'cap_site', feature = 'cap', kind = 'postfix', pattern = '80 B9 ?? ?? ?? ?? ?? 73 ?? 48 8B 81 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ??',
		expect = '80 B9', signature = 'uint32(pointer)' },
	{ name = 'start_bonus', feature = 'start', kind = 'patch', pattern = '48 83 EC 28 B8 01 00 00 00', at = 4, expect = 'B8 01 00 00 00', bytes = 'B8 02 00 00 00' },
}, ModLog)
if native.feature_ok('cap') then
	native.install('cap_site', function(call, result, faction)
		return math.max(mr.tonumber(result), 30)
	end)
end
native.log_missing()
```

#### `handle:sites(entries: table, [log: function]): table`
Searches the patterns of all entries in one pass and checks the bytes. Nothing is written yet. `log` takes finished lines of text and defaults to nothing. It returns an object with the functions below. A table that isn't a list of entries counts as an empty one, and an entry that isn't valid is marked missing with `bad entry: <reason>`. The entry names are the names of the changes, so they follow the rules for names, and two tables of one owner must not share a name.

The fields of an entry:

| Field | Used by | Meaning |
|---|---|---|
| `name`, `feature`, `kind` | all | `kind` is `anchor`, `patch`, `value`, `cave`, `frame`, `relocate`, `site`, `prefix`, `postfix`, `around` or `hook` (the same as `around`). `feature` groups the entries that work or fail together |
| `pattern` or `variants` | all | the hex pattern, which must match once. `variants` is a list of tables that can each override `pattern`, `at`, `expect` and `bytes`, tried in order, and the first that matches once and verifies wins |
| `at` | all but `anchor` | offset from the match to the site, 0 when left out |
| `expect` | all but `anchor`, `frame`, `relocate` | the bytes that must be at the site, hex with `??`. A link can leave it out when it hooks the match itself (no `at`) or has an `expect_target`, except with target `'call'`, which reads the call from it |
| `bytes` | `patch`, `cave` | `patch`: the new bytes, as long as `expect`. `cave`: the code, where `{name:4}` is a 4-byte value (`{name:1}`, `{name:8}`) that comes from a read of the same name or from the table given to `install` |
| `asm` or `asm_file` | `cave` | the code as assembly text (see `assemble`): the text itself, usually in a long string `[[ ... ]]`, or the pack path of a text file such as `'script/my_mod/caves/tick.asm'`. Fields `{name:4}` come from a read or from the table given to `install`. A plain value `{name}` must come from a read, because Plus checks an installed cave by assembling its text again with the reads alone. With `bytes` next to it, Plus refuses the entry when the two give different code, and an older Plus uses `bytes`. Without `bytes`, an older Plus raises an error for the table, so check `memreader_plus.supports.cave_asm` first. A missing file marks the entry missing with `asm file not found: <path>`, and a path that is not a `.asm` file under `script/` with `asm_file must be a script/<mod>/<name>.asm path` |
| `reads` | all | values read out of the match, `uint8`, `int32`, `call`, `rip` or `chain`, with optional `equals`, `low` and `high` checks. `from = 'other_entry'` takes a read from another entry |
| `size`, `low`, `high`, `before` | `value` | the field the mod sets later with `native.set`, and how many bytes before the site the checked opcode starts |
| `signature` | `prefix`, `postfix`, `around`, `hook` | as for the methods |
| `priority` | links and `site` | as for the methods |
| `when` | `prefix`, `postfix`, `around` | a filter condition `{ arg, reads, size }` or a list of up to 2 conditions, without `set`. Pass `{ fn = callback, set = pointer_set }` to `install` or `install_feature` for one condition, or `{ fn = callback, sets = { set1, set2 } }` for a list |
| `target`, `expect_target` | links | hook the target of the `E8` call at the site (`'call'`), the start of the function (`'start'`) or a pointer from a read, and check its first bytes |
| `grow` | `frame` | bytes for `p:frame` |
| `sites` | `relocate` | a list of `{ at, expect, bytes }` relative to the match |

An older memreader Plus refuses a link without `expect`. A Plus that accepts one sets `memreader_plus.supports.links_without_expect` to `true`, so a mod that leaves `expect` out can check the field and tell the player to update memreader Plus.

The object it returns:

- `found(name)`, `why(name)` tell whether an entry is usable and the reason when it is not: `pattern found 0 times`, `pattern found 2 times`, `unexpected bytes`, `held by another hook`, `bad entry: ...` or `disabled: ...`.
- `feature_ok(feature)` is true when every entry of the feature is usable.
- `address(name)` and `value(name, read)` give an entry's address and a value it read.
- `install(name, [callback or arguments])` and `install_feature(feature, [table of callbacks or arguments by entry name])` write the entries. They return `true`, or `false` and the reason. Every entry is checked first, so a refusal writes nothing. Patches, values, caves, frames and relocations then go in as one batch, and links are attached last. A call from inside a hooked call answers `false, 'not from inside a hooked call'` and marks nothing.
- `set(name, number)` writes a `value` entry. `remove(name)` takes back a patch, value or link, and answers `false, 'stays for the session'` for a cave, frame or relocation.
- `disable(name, why)` marks an entry as missing when a check in your script fails. `cave_value(name, placeholder)` reads a placeholder's value back out of an installed cave, also in a later game mode. `listing(name)` returns the listing of an installed `asm` cave, which the object also writes through `log` when it installs the cave.
- `log_missing()` writes one line per missing entry through `log`, once per mode, as `[my_army_mod] cap_site not found (pattern found 0 times): cap off`. `report()` returns `name=ours|vanilla|missing` joined by commas, for the crash context and a multiplayer handshake.

If Plus can't stop the other threads or one of them is inside the code to be written (`a thread is inside <owner>/<name>`, `a thread could not be checked`, `the other threads could not be suspended`), nothing is written and no entry is marked missing. The call answers `false` and the reason, `found` and `feature_ok` stay true and `report()` says `vanilla`, so the mod can try again later, for example on the first tick. Any other failure marks the entry missing with its reason and the feature is not tried again in that session. A write that could not be put back marks every patch and value of the call missing. Caves and frames that a failed batch left are marked installed, one line `install failed (<reason>), left in place: <names>` is logged, and that feature is not tried again either. A link that can't be attached takes back the links and patches of that call.

### Looking at what is installed

#### `handle:info(name: string): table | nil, string`
Returns `{ owner, name, kind, at, state }` for one change, or `nil, 'unknown name'`. `kind` is `site`, `value`, `cave`, `patch`, `frame`, `relocate`, `row`, `mem`, `proc`, `prefix`, `postfix` or `around`. A `mem` row also has `size`, and a `proc` row has `listing`. A prefix, postfix or around row also has `priority`, `calls`, `skips`, `errors` and, once it failed, `error`. `state` is one of these:

- `ours`: the bytes there are the ones you wrote.
- `held`: the saved original bytes are back.
- `missing`: something else changed the bytes.
- `copied`: a hook that came later copied those bytes, so taking them back would change dead code.
- `detached`: a link or site whose callback died with the last game mode.
- `stays`: a cave, frame or relocation, or a link or site that is attached.
#### `patch_list([owner: string]): table`
Returns the rows of `info` for every change, or for one owner.
#### `patch_info(address: pointer): table | nil`
Returns `nil` when nothing hooks or claims the address. Otherwise it returns `{ kind, other_thread_calls, links, claims }`. `kind` is `function`, `site` or `cave`. `links` lists the links in the order they run, as `{ owner, name, link, priority, calls, skips, errors, error }`, where `link` is `prefix`, `postfix`, `around` or `site`. A `hook` callback has the owner and name `''` and no counters. `claims` lists the byte ranges claimed over the hook's copied bytes, or the address, as `{ owner, name, from, to }`.

Counts are plain Lua numbers, exact up to 16,777,216.
#### `flush_log()`
Writes the link errors that wait in the log now. It does nothing inside a callback or when nothing waits. The memreader Plus script calls it every 5 seconds.
#### `capacity(): table`
Returns how full memreader Plus's tables are, for every mod together. Each entry is a table with the fields `used`, `room` and `limit`, so you read `memreader_plus.capacity().items.used`. `used` counts what mods have taken, `room` counts what fits before the table grows again, and `limit` is the size the table never grows past. When `used` reaches `limit`, the next change that needs that table answers `nil, 'full'`.

| Entry | What it counts | First room | Limit |
|---|---|---|---|
| `owners` | owners from `patcher` | 256 | 256 |
| `items` | named changes of all owners | 256 | 8192 |
| `claims` | claimed byte ranges | 4096 | 32,768 |
| `held_bytes` | saved original bytes of patches and claims | 0, then 65,536 | 1,048,576 |
| `hooks` | hooked addresses | 1000 | 1000 |
| `saved_code` | 16-byte pieces of changed code whose original bytes `find_pattern` and `read_original` see | 0, then 4096 | 65,536 |
| `pattern_cache` | remembered `find_pattern` results | 0, then 1024 | 8192 |
| `rows` | rows added with `handle:row` | 0, then 16 | 4096 |
| `file_edits` | files that carry `file_edit` edits | 0, then 4 | 4096 |
| `cave_pages` | 4 KB pages taken by caves made from assembly text | 64 | 1024 |

Where the first room reads "0, then", `room` stays 0 until a mod first uses the table. After that the table grows by doubling up to its limit. `cave_pages` grows by 16 pages at a time instead. If the game had little free memory near its code when Plus loaded, the first room is lower, down to 0.

The table also has `hop_slots`, the same number that `hop_slots()` returns. `memreader_plus.supports.capacity` is `true` on a Plus that has the function, so a mod can check the field before it calls it. Crash, exit and runtime reports carry the same numbers in one line, `memreader Plus capacity: owners 3/256, items 88/8192, ...`, where each pair is `used/limit`. That line leaves out the pattern cache, rows, file edits and cave pages.

### Crash reports

A crash or runtime report starts its list of mod changes with a block that names every owner:

```
memreader Plus changes by owner:
  my_army_mod: 2 links, 1 value, 2 caves (strength_bar Warhammer3.exe+0x2970be7, strength_icon Warhammer3.exe+0x239c3f6), 1 patch (start_bonus Warhammer3.exe+0x1a2b3c), 1 frame, 74 relocations
  other_mod: 1 link not attached
  ?: 1 code cave at Warhammer3.exe+0x2496cb4 from [string "x"]:12
memreader Plus link running: my_army_mod/raise_limit (postfix) on Warhammer3.exe+0x1c4d0
```

The counts come in the order links, values, caves, patches, frames, relocations (each site of a relocation counts), rows, mem blocks and procs. Caves, patches and procs list up to 8 names with their addresses. `link not attached` counts links whose callback died with the last game mode. A row `?:` is a plain `code_cave` call, with the script line that made it. The `link running` line names the link that was running when the game crashed. The hook lines, patch and write lines and the frames inside a cave end with `, by <owner>/<name>`, and a plain cave with `, from <script line>`. A crash or stack frame inside a `proc` shows `Plus proc <owner>/<name>, +0x<offset>`, with the source line when available.

### Rules

- Links run on the script thread only. Install links again in every game mode.
- Install frames and relocations at load, not from a callback and not while the code runs often.
- A link that fails stays attached and is logged once. Take it out with `p:remove(name)`.
- Name a change once and keep the name. Crash reports and `patch_list` show it.
- A change that alters the game model desyncs multiplayer unless every client makes it, as with `hook`.

## Reading files from packs

```lua
local text = mr.read_pack_file('text/my_mod/config.json')
if text then
	-- text holds the whole file, byte for byte
end
```

#### `read_pack_file(path: string): string | nil`
Returns the whole content of the file at `path` in the loaded packs, or `nil` when no pack has it. When several packs have the same path, it returns the copy the game itself would load. DB tables come back as the game reads them, unpacked from the compressed data packs. Reading `db/land_units_tables/data__` (about 1.7 MB) takes about 1 ms. The first call in a session also searches the game's code for its file functions, which took about 40 ms.
#### `pack_file_exists(path: string): boolean`
Returns whether any loaded pack has a file at `path`.

Both functions take a path inside the packs, with `/` or `\` between folders, 1 to 1024 bytes long. A path with a drive letter or any other `:`, one that starts with `\\`, or one with a `..` part is an argument error. The game keeps every distinct path in its table of file names until it closes, and each new path costs a little memory for the rest of the session. Look up the files your mod needs and avoid generating thousands of names.

- Paths take `/` or `\`, upper or lower case, with or without a leading `/`.
- A path must be 1 to 1024 bytes without a zero byte. A file over 64 MiB is an error.
- The files come from the game's file system, so this works in the frontend, in a campaign and in a battle. Call it from your script, not from inside a hook callback.

## Editing game files as they load

`file_edit` changes the text of a game file each time the game reads it, so your mod doesn't have to ship a copy of the vanilla file. It works on UI layouts (`.twui.xml`, loading screens included) and on the XML the game reads for models and materials, such as `.wsmodel` and `.xml.material` files. Several mods can edit the same file, and each mod's edit still applies when another mod ships a copy of that file, as long as the text it looks for is in that copy.

```lua
local ok, why = mr.file_edit({
	owner = 'my_mod', -- your mod's name, the same for all your edits
	id = 'wider_line', -- your name for this edit
	path = 'ui/frontend ui/fe_line_test.twui.xml',
	ops = {
		-- find width="400" after these two texts and before the next <image, exactly once
		{ after = { 'id="fe_line_test"', '<newstate' }, before = '<image', find = 'width="400"', with = 'width="650"' },
	},
})
if not ok then
	-- why says which op failed and how, e.g. 'op 1: find text found 0 times, expected 1'
end
```

The edit is made once, when you call `file_edit`, and the game gets the edited text on every later read of that file in the session, in every game mode. A layout the game already holds in its layout cache is dropped from the cache when you register the edit, so the next panel or component made from it uses the edited text. Components that already exist keep their old look until the game creates them again.

Templates in `ui/templates/` reach fewer layouts. Each layout in the cache carries a separate copy of every template it uses, made when the game read the layout, so a template edit reaches only layouts the game reads after the edit. `file_edit` says so in its second result. On its first start the game reads its templates and its common layouts before any mod script runs, so in the main menu those layouts keep the old templates. When a campaign loads, the game reads the campaign's layouts after the `campaign/mod` scripts have loaded, so a template edit made in a declared file or when your campaign script loads reaches them.

#### `file_edit(edit: table): true | nil, string`
Registers an edit and returns `true`, or `nil` and the reason when it was skipped. A wrong field also gives `nil` and the reason, never an error, and so does a key that `file_edit` doesn't know, such as a misspelt `prioriy`. The fields of `edit`:

- `owner`, `id`: strings of up to 63 bytes. Together they name one edit across all files. Registering the same `owner` and `id` again replaces the earlier edit, also when the new one is on another file.
- `path`: the file inside the packs, with `/` or `\`, any case, up to 259 bytes. A path with a drive letter or a `..` part is refused.
- `ops`: a list of 1 to 4096 ops, without gaps. All of them apply, or none of them.
- `priority`: a number, default 0. Edits on one file run from the lowest priority to the highest, then by `owner` and `id`, and each one works on the text the earlier ones made.
- `once`: `true` makes the edit apply to the next read of the file only. Use it for edits you register again each time, such as a loading screen sized for the next battle.

Each op starts at the top of the file and looks for each text in `after` in order (a string or a list of up to 32 strings). Then it does one of four things:

- `find` and `with`: replaces `find` with `with` between the last `after` text and the next `before` text, or the end of the file without `before`. `with = ''` removes the text, and an op without `with` is refused. `find` must occur exactly `count` times there (a whole number from 1 to 100000, default 1), and every occurrence is replaced. `before` and `count` go only with `find`.
- `insert`: puts the text right after the last `after` text, or at the top of the file when the op has no `after`.
- `attribute` and `value`: sets an attribute of the XML tag that the last `after` text ends in, whatever its value is now, and adds the attribute when the tag doesn't have it. memreader Plus writes `&`, `<`, `>`, `"`, tabs and line breaks in `value` as character references, the way CA's files do. Other control characters are refused.
- `child` and `insert`: puts the text at the start of the first child element named `child` of the element whose tag the last `after` text ends in. When the element has no such child, memreader Plus adds one around the text. An element or child written as a single tag that closes itself, such as `<callbackwithcontextlist/>`, has no body to insert into, and the op is refused with `the element has no body` or `the child <name> has no body`.

The last two need `after`, and the last `after` text must end inside the tag, before its `>`. They work on the text as the earlier edits left it, so several mods can set the same attribute: the edit that runs later wins, and each edit keeps its other changes. Use them for anything another mod may also change. This op sets the width of one component:

```lua
{ after = { '<components>', 'this="DE199156-E9F2-443F-8E2AB30457AEE911"' }, attribute = 'width', value = '290' }
```

When a `find` op no longer finds its text because an earlier edit changed it, the edit that runs later wins as well. The earlier one is skipped with a reason like `replaced by other_mod/wide_panel, which runs later`, so a higher priority beats a lower one.

`file_edit` also checks that the edited file still reads as valid XML and that no tag has an attribute twice. An edit that breaks either is skipped with a reason like `the edited file does not parse (status 11)` or `the edited file has an attribute twice in one tag`, and the other edits on that file stay. If the game's UI reader ever rejects an edited layout, it reads the layout as it ships. The reader of models and materials has no such second try. If it rejects an edited file, that one read gets whatever the reader made of the text, probably a broken model, and the next read gets the file as it ships. Up to 4096 files can carry edits at a time, with up to 4096 edits each.

Only XML files can be edited. An edit to a script, a DB table or any other file that isn't XML fails the XML check and is skipped with `the edited file does not parse (status ...)`. A file saved as UTF-16, such as a `.loc` file, is refused with `no such file, or a UTF-16 file`, the same reason a path that no pack has gets.

`file_edit` returns a second result with `true` in three cases:

- A template edit gives `applies to layouts read from now on: ...`, as explained above.
- If memreader Plus can't find the game's function that clears the layout cache, every layout edit gives `applies from the next parse only: ...`. Layouts the game already holds then keep the old text, and only layouts it reads for the first time get the edit.
- A file with exactly the same bytes as another registered file gives `same bytes as <path>: ...`. A loading screen, or another reader that doesn't name the file it reads, gets the edits of the file registered first.

A reason that starts with `off:` means memreader Plus can't make this edit now, so give your mod a fallback for it:

- `off: switched off by the player`: the player turned file edits off.
- `off: fast_xml`: after a game patch memreader Plus can't edit or check model and material files. Layout edits still work.
- `off: load_buffer not found` and the like: memreader Plus can't find the game's file reader after a patch. Every file loads as it ships.

memreader Plus writes one line in `lua_mod_log.txt` for each skipped edit, once per game mode. That includes an edit of another mod that a new edit replaced, so both mods' authors see it. It also writes one line for each game function it can't find.

#### `file_edit_remove(owner: string, id: string): boolean`
Removes the edit, and the next read of the file gets the text without it. Returns `false` when there was no such edit.
#### `file_edit_list([path: string]): table`
One entry per edited file, or only the entry of `path`: `path`, `size`, `edited_size`, `disabled`, `hits` (reads that got the edited text), `rejected` (reads where the game's reader refused the edited text), `vetoes` (reads of a file with the same bytes under another path, which got no edits), `misses` (reads of this path whose bytes differ from the ones registered) and `patches`, a list of strings like `my_mod/wider_line applied` or `my_mod/wider_line skipped: <reason>`.
#### `file_edit_preview(path: string): string | nil, string`
Returns the edited text and the original text of a file you registered edits on, or nothing for other files.
#### `file_edit_apply(text: string, ops: table): string | nil, string`
Runs `ops` on `text` and returns the edited text, or `nil` and the reason. It checks the ops the same way `file_edit` does and registers nothing. It doesn't check that the result is still valid XML.
#### `file_edit_status(): table`
`state` (`on`, `not started` before the first `file_edit`, or `off: <reason>`), `enabled` (the player's switch), `files`, `results` (edited texts held in memory), `pugi_calls` and `fast_xml_calls` (how many times the game's layout reader and its model and material reader have read a file since the first `file_edit`), `off`, a list of the parts that don't work on this game build (`fast_xml`, `validation`, `path_check`, `eviction`), and `sites`, with `true` for each game function that was found or the reason it wasn't.
#### `set_file_edits(enabled: boolean, [path: string]): true | nil, string`
Without `path`, turns every file edit on or off for the session. While they are off, `file_edit` returns `nil, 'off: switched off by the player'` and keeps nothing, and edits registered earlier wait until they are turned on again. The edits that were refused come back only when their mods register them again, which most mods do at the next load. File edits are on at the start of every game session, and memreader Plus has no MCT page to change that. With `path`, turns off the edits of that one file. The files load as they ship from their next read, and layouts in the cache are dropped so the change shows the next time the game creates them.

### Editing layouts by component

`memreader_plus.twui` writes the ops for you from component ids, so your layout edit doesn't depend on how the file is formatted. When your script calls `twui.edit`, memreader Plus reads the layout the game will load (the vanilla file or another mod's copy), finds each component, checks the values you expect and registers one `file_edit` whose ops set attributes by the GUID of each element.

```lua
local twui = memreader_plus.twui
local ok, why = twui.edit({
	owner = 'my_mod',
	id = 'small_cards',
	path = 'ui/loading_ui/battle.twui.xml',
	once = true,
	changes = {
		-- every state of unit_card_parent gets width 290, only if its width is 250 now
		{ set = 'unit_card_parent', on = 'state', values = { width = 290 }, expect = { width = 250 } },
		{ set = 'unit_card_small', on = 'image', values = { width = 22, height = 49 } },
		{ hide = 'battle/docker/radar_frame' },
	},
})
```

#### `twui.edit(edit: table): true | nil, string`
Takes the fields of `file_edit` (`owner`, `id`, `path`, `priority`, `once`) with `changes` in place of `ops`, and returns what `file_edit` returns. All changes of one call apply, or none of them. A key it doesn't know, a bad path or a missing file gives `nil` and the reason. A `set` registers even when the file already has the value, so it still wins over an earlier mod's edit of that attribute.
#### `twui.preview(edit: table, [text: string]): string, table | nil, string`
Returns the edited text and the list of ops that `twui.edit` would register, and registers nothing. `edit.path` is needed even when you pass `text`, which is then edited instead of the file. It also takes an edit with `ops` in place of `changes`. The ops run through `file_edit_apply` on the copy of the file the game would load, so the text shows what your ops do to that copy. It leaves out the edits of other mods, the order that `priority` sets and the XML check, so an edit that previews well can still be skipped or replaced when you register it.

Each change names one component with a selector:

- An id path such as `'radar_frame/frame'`. The last id is the component. Each id before it names one of its ancestors, in that order, at any depth. One id is enough when only one component in the layout has it. The ids are the names in the layout's `<hierarchy>` block, which writes each component's `id` in lower case with `_` for other characters. Both spellings work, so `kill_ratio_PH` and `kill_ratio_ph` name the same component.
- A GUID such as `'DE199156-E9F2-443F-8E2AB30457AEE911'`, the component's `this` value.

A selector that matches no component, or more than one, makes the call return `nil` and a reason like `change 2, hide frame: matches 3 components, expected 1`, and memreader Plus writes that line in `lua_mod_log.txt`.

The changes:

- `{ set = selector, values = { name = value }, on = ..., where = { ... }, expect = { ... } }` sets attributes. `on` picks the elements that get them: `'component'` (the default, the element of the component), `'state'` (each of its states), `'image'` (the image sizes in each state), `'text'` (the text settings in each state, such as `font_m_size`, `textxoffset` and `texthalign`), `'component_image'` (its list of images, where `imagepath` is) or `'engine'` (its `LayoutEngine`). `where` keeps only the elements whose attributes have these values, for example `where = { name = 'active' }` for one state. With `expect`, the call is refused unless every chosen element has these values now. An attribute the element doesn't have is added. Values are text or whole numbers below 10000000. memreader Plus escapes `&`, `<`, `>`, `"`, tabs and line breaks in them, so write context expressions as plain text.
- `{ hide = selector, expect = { ... } }` sets `visible="false"` on the component.
- `{ add_callback = selector, values = { callback_id = 'ContextListEngineItemsPerRowSetter', ... } }` adds a `callback_with_context` with these attributes to the component, and gives the component a callback list when it has none.

A change with a key it doesn't take, such as `exepct`, is refused. To swap a template, `set` the component's `template_id`. Adding new components isn't supported.

Several mods can change the same layout. When two of them `set` the same attribute of one element, the edit that runs later wins (higher priority, then `owner` and `id`), and both keep their other changes. Callbacks that two mods add to one component end up in one callback list. `expect` and `where` check the file as it ships, before any mod's edits.

The game ignores states, images, texts and engines written on a component that is part of a template (`part_of_template="true"`), so `set` with any `on` other than `'component'` returns `nil` and the reason there. Edit the template file in `ui/templates/` instead. A template edit reaches only layouts the game reads after your call, as with `file_edit`.

`twui.edit` works out the ops from the file that wins in the packs at the time of the call. After a game patch, an edit still applies when CA only moved or reformatted the component. When the id is gone, or a value in `expect` changed, the edit is skipped with a reason. The module reads layouts written the way CA writes them. A `>` inside a value, single quotes and comments are fine, but a component's `this="..."` must have no spaces around the `=`.

### Edits declared in a file

Edits that never change can go in `script/memreader_plus/file_edits/<your mod>.lua` in your pack. The file returns a list of edits without `owner`, and memreader Plus registers them right after it loads in each game mode, with the file name as the owner:

```lua
return {
	{ id = 'wider_line', path = 'ui/frontend ui/fe_line_test.twui.xml', ops = { { find = 'width="400"', with = 'width="650"', after = 'id="fe_line_test"' } } },
}
```

An entry with `changes` in place of `ops` is registered through `twui.edit`. The file runs with no access to the game or to Lua's libraries, so it can only build the table. A file that fails to load, or an entry that isn't a valid edit, is skipped with one line in `lua_mod_log.txt` naming the file, and the other files and entries still register.

Name the file after your mod, for example after your pack. When two packs have a file at the same path, the game loads only one of them, and memreader Plus can't tell that the other existed. Leave commas out of the name, since the game lists the files to memreader Plus separated by commas.

### When an edit reaches the game

- An edit reaches every read after your call. Register campaign and battle layout edits in a declared file or when your `campaign/mod` script loads. A `_lib/mod` file can run before memreader Plus has loaded (see [Modders](#modders)), so register them there inside a function or a listener. Register loading screen edits before the loading screen starts: from the campaign for the battle's loading screen, from the battle script for the one after the battle.
- The first time the game reaches the main menu, it reads the main menu layouts before any mod script runs. Edits to those layouts show from the second visit to the main menu in a session.
- A model or material the game already loaded and keeps in memory probably stays as it was until the game loads it again.
- File edits are local to each player's game. UI layouts, models and materials only change what is drawn on your screen, so editing them probably doesn't desync multiplayer.

## Understanding userdata

Userdata is a block of bytes that C code allocates and Lua can hold. A script interface such as a character is userdata:

```lua
local function get_chptr(character) return mr.read_pointer(mr.ud_topointer(character), 0x10) end
```

`get_chptr` reads at offset `0x10` because the game's character object is stored there, as explained below. CA's `tostring` prints the type of the userdata and the address of the interface object:

```lua
tostring(character)                    'CHARACTER_SCRIPT_INTERFACE (0000000049376488)' -- CA's userdata
mr.tostring(mr.ud_topointer(character)) '0000000049376488' -- the CHARACTER_SCRIPT_INTERFACE object
mr.tostring(get_chptr(character))       '00000000496D8E70' -- the game's character object
```

In WH3 a script interface userdata holds 8 bytes: the address of the `*_SCRIPT_INTERFACE` object, which `ud_topointer` returns. The game object the interface stands for is stored inside that object. Cpecific's Skill Queue reads the character at `+0x10`. For other interfaces, check the offset yourself: open the address in a memory viewer (ReClass.NET, Cheat Engine), compare several objects of the same type, and look for the heap pointer.

The same game object always gives the same userdata while it exists, so `==` works on script interfaces. Heap addresses change every run and every game mode: never keep a pointer from one mode in the next.

## Crash reports

When the game crashes, memreader Plus writes `memreader_crash_report_DDMMYY_HHMM.txt` next to `Warhammer3.exe`. It writes the report from inside the game's crash handler, so a crash on any thread gets one, and a fault the game recovers from writes nothing. The report is plain text, usually 8 to 50 KB, small enough for pastebin. If a game patch moves the crash handler so that memreader Plus can't find it, memreader Plus writes the report as soon as a fatal fault (access violation, illegal instruction, integer division by zero, stack overflow) happens on the script thread, and the report says so and why.

memreader Plus writes the report under a temporary name ending in `.tmp` and renames it when it is complete, so a report file is never cut off halfway. If the game closes while the report is being written, you find no report, only the `.tmp` file, which you can delete. Of two threads that crash at the same moment, the second one waits until the report of the first is written. After 5 seconds without a report, the crashing thread writes it itself.

memreader Plus also writes a report when the game ends itself with an error code instead of crashing, for example when a script calls `os.exit(3)`. That report starts with `the game ended itself with exit code 3 (0x00000003) through exit` and shows the native stack of the thread that ended the game, the game context, the recent script events, what mods did through memreader Plus and the mod list. It has no Lua stack and no registers. A normal quit ends with exit code 0 and writes nothing. A crash that already has a report doesn't get a second one when the game closes after it. Some errors end the game before memreader Plus can write anything, such as a fast fail, which is how `abort()` and a damaged Windows heap end a program, and they get no report.

The first lines give the time, the exception and where it happened, as `Warhammer3.exe+offset` with the start of the function around it. A C++ exception also gives its type, and an access violation gives the address that was read or written. Then the report says which thread crashed, how long the game had been running, and how much memory the game used and the PC had left.

The Lua stack comes next, innermost first, with the source file, line and function of each frame and the string, number and boolean locals of the first 12 frames. A C function's frame shows its address in the exe, which tells you which game binding the script was calling. An event handler's `eventname` is one of the locals. If the stack says `no Lua function was running`, the fault is in the game's code. For a crash on another thread, memreader Plus pauses the script thread for a moment and shows where it was.

For the crashing thread, the report shows up to 32 frames of the native call stack, each with its function, then the registers and the bytes of code around the crash. A register that points somewhere gets a short note: an address in a module, the stack, an object and its vtable, or the start of a text. When a register points into a DLL of another program, the note says `another program's DLL` and leaves out the DLL's name. A register that holds text where an address should be shows the text, such as `not readable, text "a to"`. Frames found by searching the stack for return addresses, after the function tables run out, are marked `(stack scan)` and can be wrong.

When the crash is inside the game's memory allocator, a line under the stack says that memory was damaged earlier and the code on the stack only found it. Something else wrote over the game's memory before the crash, so the function names on that stack don't point to the cause. When a register holds a bad value that sits in memory up to 4 KB from where another register points, the report names that register and the offset, such as `rcx+0x438`, and shows the 128 bytes around that spot, as bytes and as text. When no register leads to the bad value, the report shows the 128 bytes at up to 3 registers that point to plain memory, not to an object or a text. The text often names what wrote over the memory, for example a mod's text. If that text holds a file path or your Windows user name, the report leaves the bytes out.

After that the report lists what mods did through memreader Plus. Hooks come first, the ones running when the game crashed at the top, each with the file and line of its callbacks. Then every piece of game code patched in this session, and the last 24 memory writes, newest first. Each patch and write names the script line that made it, and repeated patches or writes from one line are counted in one entry. An entry shows the lowest and highest address of its changes. When the changes do not touch each other, it says `spread between` and `(not one block)`. Most of the code between those two addresses was not changed, so a crash there does not point at the mod. Changes made through `patcher` also name the owner and the change, and a block at the start of this list shows every owner's changes (see [Patching with owners](#patching-with-owners)).

Near the end, the report names a DLL that another program loaded into the game only where the DLL is part of the crash: as the module the fault happened in, or in a frame of the native or Lua stack. It also names a DLL that changes how the game measures time, as speed hacks and trainers do, together with each timing function it hooks, such as `QueryPerformanceCounter`. The report doesn't list the other DLLs, because people post these reports in public and the names would show what else runs on their PC. After that come the game version, the command line and the crash folder. It lists every mod in load order with its file size, date, Workshop id and folder. The list holds up to 2048 mods and 1024 search paths, and when a game has more, or the report runs out of room, a line such as `and 56 more mods not listed` gives the count of the rest. Last, it names the crash files the game wrote for the same crash (`.mdmp` and `.stack.txt`).

Near the top, `Mods using memreader Plus this session` lists every script that used memreader Plus since the game started, one line each: the file name, its path, the modes it was used in (such as `battle, campaign`) and how many calls, writes, patches, caves, hooks, links and rows it made. Reads are not counted, since a read cannot crash the game, so a script that only reads is not listed. A script that used Plus in an earlier battle or campaign stays listed. The scripts of memreader Plus are left out.

A short `Game context` block says what was going on: the mode (frontend, campaign or battle), the phase (main menu, loading a campaign, campaign, loading a battle, battle, or quitting after the player clicked Quit) and, in a campaign, the campaign, campaign type, whether it is multiplayer, difficulty, turn number, your faction, the human factions and the faction whose turn it is. In a battle it adds the battle type. A small script in memreader Plus's pack fills these in at safe moments, because the Lua state may be broken when the game crashes. In a campaign it runs on the first tick, at every new turn and at the start of every faction's turn, and in a battle when the battle scripts load. A turn number is the turn of the last update, so a crash in the middle of a round shows that round.

The report also lists the MCT settings of the mods in your game, as they were the last time MCT loaded or you closed its panel after a change.

A `Recent script events` block lists the last 32 different events the game sent to scripts, newest first, with how often each one came and how long before the crash it came last. For a character or an army that was destroyed (`CharacterDestroyed`, `CharacterConvalescedOrKilled`, `MilitaryForceDestroyed`), the line also shows the last 3 of them: the command queue index, the faction and, for a character, the keys of its name. The same script records them by wrapping `core:event_callback`, which adds about 0.06 to 0.34 µs to each event. When another mod replaces `core:event_callback` later, the script wraps the new one once the game has created its interface, at the first tick of a campaign and when a battle starts.

Paths under your user profile show as `%USERPROFILE%`, and the folder of the Steam library the game is installed in shows as `<Steam library>`, whichever kind of slash the path uses. memreader Plus doesn't write your computer name, Steam account or IP address into the report.

The time stamp in the report's file name is the same as in the name of the script log of that Lua state (`script_log_DDMMYY_HHMM.txt`), so you can find the log that belongs to a report. If script logging is off, the time stamp is the time the game started.

Crash reports are on by default. To change the setting from Lua, call:

#### `set_crash_reports(enabled: boolean): boolean`
Turns crash reports on or off and returns the previous setting.

#### `set_crash_context(name: string, value?: string)`
Adds or changes one line of the report's `Game context` block. Without a value, the line is removed. A name is cut at 23 characters and a value at 159, new lines become spaces, and there is room for 12 lines. Your mod can use it to put its state in the report.

#### `note_crash_event(name: string, detail?: string)`
Adds `name` to the report's `Recent script events` block, the way the memreader Plus script records each game event. Your mod can use it to mark its steps, for example right before it changes game data. A name is cut at 47 characters, and a value that is not a string is ignored. The report keeps the last 3 details given for each name and shows them after the time, newest first. A detail is cut at 95 characters.

#### `set_crash_settings(text?: string): boolean`
Sets the text of the report's MCT settings block and returns `true`. The memreader Plus script calls it with the settings of every mod on MCT, so you only need it for a different list, and the next MCT refresh replaces your text. The text should hold one `[mod]` heading line and then one `  option = value` line for each setting. A text over 16384 bytes is cut after the last full line, and the line `... cut: the settings list reached its size limit` takes the place of what was left out. Control characters other than new lines become spaces. Without a string, or with an empty one, the block says that no settings are recorded. The report shows how many seconds ago the text was set.

## Runtime report

A runtime report shows what the game and your mods look like right now, without a crash. Use it when a mod misbehaves, the game freezes or memreader Plus does not start.

Call `memreader_plus_runtime_report()` or `write_runtime_report` (below) and memreader Plus writes `memreader_runtime_report_DDMMYY_HHMMSS.txt` into the game folder, next to `Warhammer3.exe` (Steam: Manage > Browse local files). The name includes the seconds, so a second report doesn't replace the first. The report is written when crash reports are off too, because your script asked for it.

The report is plain text with the parts of a crash report that don't need a crash. It starts with the time and the line `written on request, nothing crashed`, then gives the thread that runs the scripts and the script log, how long the game has been running, memory, the game context and the recent script events. After those come the hooks, patches and memory writes that mods made through memreader Plus, the game version, the command line and the mod list in load order. Paths under your user profile show as `%USERPROFILE%` and the Steam library folder as `<Steam library>`, as in a crash report.

It also lists the MCT settings of every enabled mod that has an MCT page: the mod's key and title, then each checkbox, slider, dropdown, radio and text option with its current value. Text values are cut at 80 characters. The list has room for about 16 KB, and a line says how many mods did not fit. memreader Plus's script updates the list when MCT loads and when you close the MCT panel after a change. A change you made in the panel and have not saved yet is not in it.

If the scripts of memreader Plus fail to load its DLL, `memreader_plus_runtime_report()` still works and writes a shorter report from the scripts, with `Lua only` in its first line. That report gives the reason the loader logged, the size of the DLL file in the game folder and whether it matches the copy in the pack, whether memreader Plus and the original memreader are loaded, the MCT settings and the last 60 lines of `lua_mod_log.txt` that mention memreader, with the same two path masks.

When you report a problem, ask for the report while the problem is still there or right after it, because the report shows the game as it is when the call runs. Attach the file to your message, and attach the crash report too if the game crashed.

The global function `memreader_plus_runtime_report()` also works when memreader Plus did not start. It returns `true` and the file name, or `false` and a message.

#### `write_runtime_report(): string | nil, string`
Writes a runtime report into the folder of the crash reports and returns its file name without the folder. If the report can't be written, it returns `nil` and a message: the folder is unknown, the report thread is busy or stopped, or the file could not be saved. It works when crash reports are off. The call waits up to 5 seconds for the report thread.

## Both mods installed

Players will often have memreader and memreader Plus enabled together. The game runs the `_lib/mod` files in alphabetical order, so memreader Plus starts from `script/_lib/mod/!memreader_plus_boot.lua`, a file that runs before the loaders of both mods. It loads memreader Plus and registers it under the module name of Cpecific's DLL. Both mods also ship a loader at the same path, `script/_lib/mod/memreader.lua`, and the game uses the copy from the pack whose `mod` line comes first in the mod list.

1. If memreader Plus is listed first, its `memreader.lua` finds memreader Plus already loaded and does nothing else. Cpecific's loader never runs.
2. If Cpecific's memreader is listed first, Cpecific's loader asks for its DLL, gets memreader Plus instead and sets `_G.memreader` to it. Cpecific's DLL is not loaded.

memreader Plus replaces Cpecific's memreader in any load order, and every mod that uses `_G.memreader` ends up using memreader Plus. A `_lib/mod` file whose name sorts before `!memreader_plus_boot.lua` runs before either mod loads and finds no `_G.memreader`. If memreader Plus cannot write its DLL (two game instances running different versions lock the file), it logs `cannot write ...` and does not load. Cpecific's loader then loads Cpecific's DLL, and `_G.memreader` is Cpecific's.

## Other mods that use memreader Plus

Some mods ship a copy of memreader Plus inside their pack. Each release of memreader Plus keeps its scripts in a folder named after the release, under `script/memreader_plus/`, and the start file loads the newest release it finds there, whatever the load order. Copies made before this layout use only the old loader paths. By the time they run, the newest memreader Plus is already loaded, so they stop without loading anything. If you ship a copy in your mod, take all of `script/memreader_plus/` and the `script/_lib/mod/` files of one release and keep them unchanged.

## API reference

`typeA:typeB` means that you pass a `typeA` value and the library casts it to `typeB`.\
`argName: type` names an argument.

| Name in this reference | What it is |
|---|---|
| `float` | a Lua number (a 32-bit float in the game) |
| `string` | a Lua string. As an address or integer it is raw little-endian bytes: `'\16\0\0\0'` is 16 |
| `pointer` | a typed 64-bit address (userdata) |
| `uint8..int32` | a typed integer (userdata): `uint8`, `int8`, `uint16`, `int16`, `uint32`, `int32` |
| `int64`, `uint64` | a typed 64-bit integer (userdata) |

### Values

#### `pointer(string:LPVOID): pointer`
#### `pointer(pointer): pointer`
Returns a pointer. A string gives its first 8 bytes. A shorter string is padded with zeros.
#### `uint8(float): uint8`
#### `uint8(string:UINT8): uint8`
`int8`, `uint16`, `int16`, `uint32`, `int32`, `int64` and `uint64` have the same declarations.\
Returns a typed integer. A number is cut to the type like a C cast. A string gives as many bytes as the type holds. A shorter string is padded with zeros.
#### `base: pointer`
The address of `Warhammer3.exe` in memory: `0x0000000140000000`. The game always loads its exe at this address.
#### `version: float`
`1.2`, the memreader API version. memreader Plus keeps it at 1.2 on purpose (see [Both mods installed](#both-mods-installed)).
#### `plus_version: string`
The version of memreader Plus as text, three numbers separated by dots.

### Addition +
#### `add(float, float): float`
#### `add(float, uint8..int32): float`
#### `add(pointer, float:INT64): pointer`
#### `add(pointer, string:UINT32): pointer`
#### `add(pointer, uint8..int32): pointer`
#### `add(uint8..int32, float:UINT32): uint8..int32`
#### `add(uint8..int32, string:UINT32): uint8..int32`
#### `add(uint8..int32, uint8..int32): uint8..int32`
`add(pointer, -16)` subtracts 16. (memreader 1.2 added `0xFFFFFFF0`.)

### Subtraction -
#### `sub(float, float): float`
#### `sub(float, uint8..int32): float`
#### `sub(pointer, float:INT64): pointer`
#### `sub(pointer, string:UINT32): pointer`
#### `sub(pointer, pointer): pointer`
#### `sub(pointer, uint8..int32): pointer`
#### `sub(uint8..int32, float:UINT32): uint8..int32`
#### `sub(uint8..int32, string:UINT32): uint8..int32`
#### `sub(uint8..int32, uint8..int32): uint8..int32`

### Multiplication *
#### `mult(float, float): float`
#### `mult(float, uint8..int32): float`
#### `mult(uint8..int32, float:UINT32): uint8..int32`
#### `mult(uint8..int32, string:UINT32): uint8..int32`
#### `mult(uint8..int32, uint8..int32): uint8..int32`

### Division /
#### `div(float, float): float`
#### `div(float, uint8..int32): float`
#### `div(pointer:ptrdiff_t, float:UINT32): pointer`
#### `div(pointer:ptrdiff_t, string:UINT32): pointer`
#### `div(pointer:ptrdiff_t, uint8..int32): pointer`
#### `div(uint8..int32, float:UINT32): uint8..int32`
#### `div(uint8..int32, string:UINT32): uint8..int32`
#### `div(uint8..int32, uint8..int32): uint8..int32`
Signed types divide as signed: `div(int32(-8), 2)` is -4. Division of a typed integer by zero is a Lua error. `div(float, 0)` gives `inf` or `nan`, as in Lua.

The arithmetic and comparison functions also take `int64` and `uint64`. `uint64` compares and divides as unsigned: `div(uint64 0xFFFFFFFFFFFFFFFF, 2)` is 0x7FFFFFFFFFFFFFFF. A string used with an `int64` or `uint64` counts as its first 8 bytes.

### Bitwise operations
#### `band(a, b): typed value`
#### `bor(a, b): typed value`
#### `bxor(a, b): typed value`
#### `bnot(a): typed value`
#### `lshift(a, shift: float): typed value`
#### `rshift(a, shift: float): typed value`
Perform 64-bit bitwise AND, OR, XOR, NOT and shifts. `a` and `b` can be a typed integer, a pointer, a number, or raw little-endian bytes (up to 8 bytes). The result keeps the type of the first argument, or returns `uint64` when the first argument is a number or a string. `shift` must be a whole number from 0 to 63, and `rshift` fills the top bits with zeros.

### Comparison
#### `eq(pointer, string:LPVOID): boolean`
#### `eq(pointer, pointer): boolean`
#### `eq(uint8..int32, float:UINT32): boolean`
#### `eq(uint8..int32, string:UINT32): boolean`
#### `eq(uint8..int32, uint8..int32): boolean`
#### `eq := ==`
#### `lt := <`
#### `gt := >`
`lt` and `gt` take the same argument types as `eq`. Signed types compare as signed: `gt(int32(-1), 5)` is false.
#### `is_null(value): boolean`
`true` for `nil`, `false`, a null pointer, a string whose first 8 bytes are zero (or all of it, when it is shorter, so `''` counts), a number between -1 and 1 and a zero typed integer. Any other pointer, string, number or typed integer gives `false`. A table or `true` raises an error.\
memreader 1.2 has no `is_null`. A mod that must also run with only Cpecific's DLL installed compares with `mr.eq(ptr, '\0\0\0\0\0\0\0\0')`.

### Reading
Every read takes an address and an optional `offset`, and reads at `address + offset`.\
`offset` can be `nil` (0), `float:INT64`, `string:UINT32` or a typed integer. A value of any other type counts as 0.\
To pass a later argument, you must also pass the offset, for example `read_uint32(p, nil, true)`. In `read_uint32(p, true)`, `true` is taken as the offset, which counts as 0, and the call returns a plain number.\
A read of an address that cannot be read is a Lua error: `failed to read memory`.

#### `read_float(pointer, [offset]): float`
#### `read_double(pointer, [offset]): float`
The double is returned as a Lua number, so it has float precision.
#### `read_pointer(pointer, [offset]): pointer`
#### `read_uint8(pointer, [offset]): float`
#### `read_uint8(pointer, [offset], return_userdata: boolean): uint8`
`int8`, `uint16`, `int16`, `uint32` and `int32` have the same declarations.\
If you pass `return_userdata=true`, the function returns a typed integer instead of a Lua number.
#### `read_int64(pointer, [offset]): int64`
#### `read_uint64(pointer, [offset]): uint64`
These two always return a typed integer.
#### `read_boolean(pointer, [offset]): boolean`
Returns `true` if the byte is not `0x00`.
#### `read_string(pointer, [offset], isPtr: boolean, isWide: boolean): string`
Reads a `CA::String`. Long text is stored as `{ UINT32 length; UINT32 capacity; char *text; }`. The game stores text of up to 14 characters inline in the same 16 bytes. `read_string` reads both forms. If the inline text is longer than the 15 bytes the inline form holds, the call raises the error `not a CA string`. This can happen only with `isWide=true`, for an inline length above 7.\
`isWide=true` returns the raw UTF-16 bytes, as in memreader 1.2. Use `read_unistring` for readable text.\
With `isPtr=true`, `read_string` behaves like this code:
```lua
local p = read_pointer(ptr, offset)
return read_string(p, 0, false, isWide)
```
`read_string(read_pointer(p, off), 0)` gives the same result and reads more clearly. The flag form does not create the intermediate pointer value, which helps in tight loops.
#### `read_unistring(pointer, [offset]): string`
Reads a `CA::UniString` (wide characters, inline or behind a pointer) and returns UTF-8 text.
#### `read_array(pointer, [offset]): float, pointer`
#### `read_array(pointer, [offset], return_userdata: boolean): int32, pointer`
Structure for a CA vector: `{ UINT32 capacity; INT32 size; T *data; }`\
Returns the size of the vector and a pointer to its data. The pointer is NULL when the size is 0 or less. To read the elements as well, use `read_vector` (see [Reading structures](#reading-structures)).
#### `read_rowidx(pEntry: pointer, [offset], base: pointer, entry_size: float): float`
`read_rowidx` behaves like this code:
```lua
local entry = read_pointer(pEntry, offset)
return 1 + (entry - base) / entry_size
```
The division is done in integers. An `entry_size` below 1 is an error.
#### `read(pointer, [offset], bytes: float): string`
Reads `bytes` from memory. The string holds raw data and is not null terminated. At most 16 MiB per call. A size below 1, NaN, or a size that is not a number gives `''`.
#### `is_readable(pointer, [size: float]): boolean`
Returns whether every page covering `size` bytes at `pointer` (default 1, up to 16 MiB) is committed and readable, without `PAGE_NOACCESS` or `PAGE_GUARD`. It queries Windows page protection instead of reading the memory, so it does not trigger an access violation.

### Writing
#### `write(pointer, [offset], boolean)`
Writes 1 byte.
#### `write(pointer, [offset], float)`
Writes a 4-byte float.
#### `write(pointer, [offset], string)`
Writes the string's bytes.
#### `write(pointer, [offset], pointer)`
#### `write(pointer, [offset], uint8..int32)`
Writes as many bytes as the type has: 1 byte for `uint8`, 8 bytes for a pointer, `int64` or `uint64`.

```lua
mr.write(ptr, 0x0100, false) -- boolean (1 byte)
mr.write(ptr, 0x0100, 165.48) -- float
mr.write(ptr, 0x0100, 'das\0\0\0\1\2\89fuw') -- array of bytes
mr.write(ptr, 0x0100, mr.pointer('\0\0\0\64\1\0\0\0')) -- pointer 0x0000000140000000
mr.write(ptr, 0x0100, mr.uint32('\0\0\0\64')) -- uint32 0x40000000
mr.write(ptr, 0x0100, mr.uint16(0x4000)) -- uint16 0x4000
mr.write(ptr, 0x0100, mr.uint8(0x40)) -- uint8 0x40
```

`write` also writes into the game's code, its read-only data and other modules. It copies directly when the memory is writable. Otherwise it makes the page writable for the write and restores the old protection, and for a write that spans more than two protected pages it patches one page at a time. Memory that is not committed fails with `failed to write memory`. `patch` does the same for the exe and also checks the old bytes first.

A `write` into the first instructions of a function that memreader Plus has hooked is refused with a Lua error. The game runs those instructions from the hook's copy, so a change there would never run.

### Finding code
#### `find_pattern(pattern: string): pointer | nil, float`
Searches the game's code for bytes written as hex, with `??` for any byte, for example `'B9 ?? 00 00 00 8B 80 ?? ?? ?? ??'`. Returns the address of the first match (or `nil`) and the number of matches. The pattern must start with a known byte and can be at most 256 bytes long.\
Check that the count is exactly 1 before you use the address: 0 means the code changed, more than 1 means the pattern is too short. Put `??` over every byte a game patch may move (struct offsets, call targets) and over every byte your mod changes, so the pattern still matches after the next patch and after your script runs again in the next game mode.\
`find_pattern` ignores hooks made by memreader Plus. Where one of them has replaced bytes, it compares the original bytes. Hooks made by other tools change the bytes, and a pattern that covers them may stop matching. The reads do not ignore hooks: `read`, `read_uint8` and the other reads of a hooked function's first bytes return the hook's jump. `read_original` returns the bytes that `find_pattern` compares.\
The game's code stays at the same address for the whole game session, so memreader Plus keeps the result of each pattern it has searched, for up to 1024 different patterns. When your script calls `find_pattern` again with the same pattern string, in the same game mode or a later one, it gets the kept address and count at once, also when the count was 0 or more than 1. Only the exact text counts: `'B9 ?? 00'` and `'B9 ?? 00 '` are searched separately. The kept result describes the code at the first search. If something other than a memreader Plus hook, `patch`, `relocate_field` or `grow_frame` changes the code later, for example `write` or another tool, a new search could give a different result, but the kept one is returned. Patterns beyond the first 1024 are searched again on every call, and a pattern that fails to parse is never kept.
#### `find_patterns(patterns: table): table, table`
Searches for up to 64 patterns in one pass over the game's code. `patterns` is an array of pattern strings in the `find_pattern` format. The first result holds, for each pattern, the address of its first match or `false`. The second holds the number of matches. Patterns searched before, by either function, come from the kept results, and only the others are searched. Plus keeps the results of up to 8192 patterns per session, and searches the patterns past that every time. A mod with many patterns loads faster this way. One `find_pattern` call takes about 18 ms, and one `find_patterns` call with the 30 patterns of Adjustable Army Size takes about 130 ms. In one game session on build 9.0.2.0, the 86 patterns of Adjustable Army Size, Legendary Unlocked and Unit Size Multiplier took 460 to 640 ms the first time they were searched. Every later search of them took about 0.3 ms, in the frontend, in a campaign and in a battle.
#### `read_original(pointer, [offset], bytes: float): string`
Returns `bytes` bytes (1 to 4096) of the game's code at `pointer + offset` as `find_pattern` sees them. Where a memreader Plus hook, `patch`, `relocate_field` or `grow_frame` changed the code, you get the bytes from before the change. Everywhere else, including code changed with `write`, you get the bytes that are there now. The range must be inside `Warhammer3.exe`, and a size outside 1 to 4096 is an error.\
With two arguments the second one is the size, so `read_original(p, 16)` reads 16 bytes at `p`. The other reads always take the second argument as the offset: `read(p, 16)` reads at `p + 16`, has no size and returns `''`.\
Use it to read an operand from the first bytes of a function that may be hooked, by your mod or another one, in this game mode or an earlier one. `hook_info(address).original` is no replacement. It is the hook's trampoline, a copy of the first instructions in other memory. An instruction there that addresses memory relative to its position has different offset bytes than in the game's code. After the copied instructions the trampoline holds its jump back into the game's code, not the rest of the function.\
memreader Plus keeps the original bytes of up to 65,536 changed spots per session. A change takes one spot for every 16 bytes it covers, at least one, and a change to code whose original bytes are already kept takes none. Once all 65,536 are used, or Windows can't give the memory for more, code changed later shows its new bytes to `find_pattern` and `read_original`. memreader Plus then writes one line about it to `memreader_plus_refused.txt`, unless the file already holds 32 lines for the session.
#### `function_start(address: pointer): pointer, pointer | nil`
Returns the start of the game function that contains `address`, and the end of the code range that holds `address`. It reads the exe's function table, the same one Windows uses to unwind the stack. Some functions are split into several ranges, and then the start is that of the first range while the end belongs to the range around `address`. Returns `nil` for an address in no listed function: data, padding between functions, or a small function that never calls anything and so has no table entry. An address outside `Warhammer3.exe` is an error.\
Use it to hook a function you find by a pattern inside its body. The middle of a function often stays the same across game patches when its first bytes change, so one pattern there plus `function_start` can replace a list of per-build patterns for the start.

### Modules
#### `modules(): iterator of { base: pointer, size: float, name: string, path: string }`
```lua
for module in mr.modules() do
	out('base = ' .. mr.tostring(module.base) .. ', size = ' .. tostring(module.size) .. ', name = ' .. module.name .. ', path = ' .. module.path)
end
```
The entries are plain tables. (In memreader 1.2 they are userdata with the same fields.)
#### `module_export(module: string, name: string): pointer | nil`
Returns the address of exported function `name` in the already loaded DLL `module`, or `nil` when the module is not loaded or does not export `name`.
#### `build_id(): table`
Returns `{ id = string, timestamp = uint32, image_size = uint32 }` read from `Warhammer3.exe`'s PE header. `id` formats them as `<8 hex timestamp>_<hex image_size>`, so scripts can key build checks on the exact executable.

### Misc: type
#### `type(nil): 'nil'`
#### `type(boolean): 'boolean'`
#### `type(float): 'float'`
#### `type(string): 'bytes'`
#### `type(pointer): 'pointer'`
#### `type(uint8..int32): 'uint8'..'int32'`
#### `type(int64 | uint64): 'int64' | 'uint64'`
Any other type (a table, a function) is an error.

### Misc: tostring
#### `tostring(nil | boolean | float): string`
Returns what Lua's `tostring` returns.
#### `tostring(string): string`
Returns the hex representation of the bytes.
#### `tostring(pointer): string // %p`
16 hex digits, no `0x`: `0000000140000000`.
#### `tostring(uint8..int64): string // %lld`
#### `tostring(uint64): string // %llu`
The value in decimal.

### Misc: tonumber
#### `tonumber(float:UINT32): float`
#### `tonumber(string:UINT32): float`
#### `tonumber(pointer): 0`
A pointer gives 0. Print pointers with `mr.tostring`.
#### `tonumber(uint8..uint64): float`
Signed types give negative numbers: `tonumber(int32(-1))` is -1.

### Misc: userdata
#### `ud_topointer(userdata): pointer`
Returns the pointer stored in a userdata. For a script interface such as `CHARACTER_SCRIPT_INTERFACE`, that is the address of the interface object. See [Understanding userdata](#understanding-userdata).
```lua
local chptr = mr.ud_topointer(character)
chptr = mr.read_pointer(chptr, 0x10)
```
#### `ud_debug(userdata): float, pointer`
Returns the Lua type of the value (`TValue.tt`) and its pointer (`TValue.value.p`). The field names are from the Lua 5.1 source.

### Misc: createtable
#### `createtable(narr, nrec): table`
Creates a new table with space for `narr` array entries and `nrec` hash entries.\
`narr` and `nrec` can be `float:UINT32`, `string:UINT32` or `uint8..int32`. Each is capped at 2^20.

### Misc: timing
#### `ticks(): uint64`
Returns the current value of the high-resolution clock (`QueryPerformanceCounter`).
#### `elapsed_us(since: uint64): float`
Returns the microseconds since a `ticks()` value. Any other argument is an error. The result is exact for about the first 16 seconds and has about 7 significant digits after that.
```lua
local start = mr.ticks()
do_work()
out(('took %.1f us'):format(mr.elapsed_us(start)))
```

## Differences from memreader 1.2

| | memreader 1.2 (Workshop 2789863945) | memreader Plus |
|---|---|---|
| Every read | a `ReadProcessMemory` call: about 800 ns per read in game | a guarded direct copy: about 120 ns per `read_uint32` in game (a new exact typed value costs more). A bad address is still a Lua error |
| `read` / `read_string` of 1024 bytes or more | crashes the game | works |
| Signed types in `div`, `gt`, `lt`, `tonumber` | treated as unsigned: `div(int32(-8), 2)` = 2147483644, `gt(int32(-1), 5)` = true, `tonumber(int32(-1))` = 1.8e19 | signed: -4, false, -1 |
| `add(pointer, -16)` | adds 0xFFFFFFF0 | subtracts 16 |
| Typed value as offset (`read_uint16(base, uint8(2))`) | offset ignored, reads at `base` | reads at `base + 2` |
| `tonumber(uint8(9))` | 0 | 9 |
| `uint8('\7')`, `gt(uint8(5), 1)`, `eq(pointer, 16)` | error | 7, true, true |
| `read_string` of a short CA string (up to 14 characters) | reads the characters as a length and a pointer: garbage, an error or a crash | returns the text |
| Two reads of the same value | two different userdata: `a == b` is false | the same userdata: `==` and table keys work |
| `modules()` entries | userdata | plain tables with the same fields |
| `div(x, 0)`, `write(addr, 0, nil)`, `ud_topointer(5)` | undefined | a Lua error that names the problem |
| `div(pointer 0x8000000000000000, -1)` | crashes the game | wraps to 0x8000000000000000 |
| `read` of more than 16 MiB | tries to allocate it | error `cannot read more than 16777216 bytes at once` |
| `createtable(1e9)` | asks for about 16 GB | size hints capped at 2^20 each |
| `read_rowidx` | divides in float: off by one above 16 MiB | integer division, and a row size below 1 is an error |
| Padding bytes of typed values | not initialised | zeroed |
| New functions | | `int64`, `uint64`, `band`, `bor`, `bxor`, `bnot`, `lshift`, `rshift`, `is_null`, `is_readable`, `read_int64`, `read_uint64`, `read_double`, `read_unistring`, `read_struct`, `read_vector`, `read_list`, `read_chain`, `find_pattern`, `find_patterns`, `function_start`, `read_original`, `build_id`, `module_export`, `call`, `call_locked`, `alloc`, `virtual_alloc`, `virtual_free`, `hook`, `hook_next`, `unhook`, `hook_info`, `hook_depth`, `hook_site`, `code_cave`, `game_alloc`, `game_free`, `patch`, `relocate_field`, `grow_frame`, `commit_stack`, `hop_slots`, `capacity`, `vector_reserve`, `vector_insert`, `vector_erase`, `string_set`, `unistring_set`, `map_find_key`, `map_add_key`, `map_remove_key`, `list_insert`, `list_erase`, `read_pack_file`, `pack_file_exists`, `file_edit`, `file_edit_remove`, `file_edit_list`, `file_edit_preview`, `file_edit_apply`, `file_edit_status`, `set_file_edits`, `ticks`, `elapsed_us`, `set_crash_reports`, `set_crash_context`, `note_crash_event`, `set_crash_settings`, `write_runtime_report`, `assemble`, `disassemble`, `patcher`, `patch_list`, `patch_info`, `flush_log`, `pointer_set`, `slot_fits`, the field `plus_version` and the tables `twui` and `supports` |
| Lua globals | `_G.memreader` | `_G.memreader_plus`, and `_G.memreader` for compatibility |
| DLL in the game folder | `twwh3-memreader.dll`, rewritten only when the loaded `version` differs | `twwh3-memreader_plus.dll`, rewritten whenever its bytes differ from the pack |
| Metatables | `memreader.module`, `memreader.snapshot` | none, so nothing collides when both DLLs load |

`tests/offline.lua` lists every intended difference from memreader 1.2 in `CHANGED` and `FIXED`.

The module is a Windows DLL that the loader loads with `require`, so it works only on Windows x64.

## Building from source

Needs Visual Studio 2022 (C tools, with `ml64` for the assembly file), CMake and Python 3.13. You don't need RPFM to build the pack. `build.ps1` calls `tools/build_pack.py`, which writes the `.pack` file directly.

```
pwsh -File build.ps1          # DLL -> dist\pack -> ..\memreader_plus.pack
pwsh -File tests\run.ps1      # tests
```

| Folder | What |
|---|---|
| `script/` | the Lua in the pack: loaders, the crash context script, the declared sites and the TWUI module |
| `src/` | the DLL's C and assembly source |
| `vendor/` | Lua 5.1 (with the game's float numbers), MinHook, Zydis and the Zycore headers |
| `tools/` | pack building and helper scripts |
| `tests/` | tests |

## Credits and license

memreader by Cpecific (MIT, https://github.com/Cpecific/twwh2-memreader), which was based on [squeek502/memreader](https://github.com/squeek502/memreader). memreader Plus keeps Cpecific's API and license. See `LICENSE.md`.

Lua 5.1 by Lua.org, PUC-Rio (MIT, https://www.lua.org), in `vendor/lua-5.1/`, set up for the game's 32-bit float numbers.

MinHook by Tsuda Kageyu (BSD 2-clause, https://github.com/TsudaKageyu/minhook), in `vendor/minhook/` with its `LICENSE.txt`. The only change is in `src/buffer.c`, where `MEMORY_BLOCK_SIZE` is 64 KB instead of 4 KB. One block therefore holds 1023 hook trampolines instead of 63.

Zydis 4.1.1 and the Zycore headers by zyantific (MIT, https://github.com/zyantific/zydis), unchanged in `vendor/zydis/` and `vendor/zycore/` with their `LICENSE` files. They assemble and disassemble the code of `assemble`, `disassemble` and asm caves.
