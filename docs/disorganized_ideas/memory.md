# Memory

## Allocator

### Configuration and Implementation

The runtime module implements native allocation in `memory.qxs`,
`allocation_regions.qxs`, `medium_allocator.qxs`, and the backing collectors.
`DEFAULT_ALLOCATOR` exposes single-object, multiple-object, compile-time
size/alignment, and virtual size/alignment allocation interfaces. Allocation
and deallocation use the same size-class selection rule and require the
original layout.

`allocator_allocation_region_bits` configures the address-bit count defining the
region size as `1 << allocator_allocation_region_bits` bytes. The default is
sixteen bits, giving a 64 KiB region. Native configurations require at least
twelve bits and sufficient address width for a mapping twice the region size.
The bitmap contains enough 32-bit words to describe the entire region at the
minimum eight-byte slot size. Slot counts exclude header storage.

Small allocation classes are limited to 8 KiB and one eighth of the region
size, whichever is smaller. The default cutoff is 8 KiB. The complete header
and class-specific alignment padding occupy at most one eighth
of the region, leaving at least seven eighths available for payload slots. A
maximum-sized class has room for at least seven slots after metadata.

The generated class progression is 8, 12, 16, 24, 32, 48, and successive doublings
of the power-of-two and intermediate classes. Each class alignment is its largest
power-of-two divisor, capped at the 4096-byte mapping alignment. `STATIC_VAR`
tracks the block size and increment. `STATIC_WHILE` expands the classes during
compilation. Static routing, dynamic routing, and thread-cache cleanup use this
same progression. Compile-time layouts select a specialization without a runtime
size search. Runtime layouts select the first class satisfying both size and
alignment. Layouts exceeding the generated classes use the page allocator.

The allocator accepts nonzero power-of-two alignments. An alignment above
4096 bytes takes the page path even for a small payload. The allocator reserves
one extra alignment interval, rounds the payload address up to the next aligned
address, and records the original address in the preceding word. An empty
payload occupies at least one byte. The padded byte count selects the allocation
path on both allocation and deallocation. Multiplication overflow, padding
overflow, and mapping failure propagate through the allocation-failure path.

### Medium and large allocations

The runtime samples physical memory once at allocator initialization. It divides
the byte count by the nonzero `allocator_medium_memory_divisor` option, clamps
the result to 64 KiB through 2 MiB, and rounds down to a multiple of 4 KiB.
The default divisor of 65,536 gives an inclusive medium limit of 256 KiB on
a 16 GiB host and 1 MiB on a 64 GiB host. If memory detection fails, the
limit is 256 KiB. A fixed process limit lets every thread reproduce the same
decision from the original layout. Each larger allocation owns a dedicated OS
mapping that the allocator releases on deallocation.

Medium allocations use runs of contiguous 4 KiB units. An extent has a
power-of-two payload size chosen to accommodate four maximum-sized runs,
subject to a 4 MiB cap. The allocator reserves twice the payload size plus
the descriptor size to align the payload to its own size. The descriptor
immediately precedes the payload and stores the owning shard, boundary
lengths and free-list links. The allocator locates the descriptor by rounding
the run address down to an extent boundary. Windows commits the descriptor
and payload within the reservation.

Each thread can cache up to 32 runs from a single extent. Their combined
rounded size cannot exceed the medium limit. A 32-bit occupancy mask indexes
the slots. Each length has a list of slots for exact-size reuse. On overflow,
the thread returns a duplicate directly to the shared allocator. For a new
length, it evicts one cached run and caches the incoming run if it fits the
byte and extent limits. Otherwise it returns the incoming run to its shard.
A free therefore returns at most two runs to shared storage. Thread shutdown
drains all occupied slots under one acquisition of the owning shard mutex.
Cached runs count as issued until they reach the shared allocator.

Threads select one of 16 shards in round-robin order on their first medium
allocation. Each shard initializes its bin table on first use. Two levels of
bitmaps select the shortest fitting free run. Allocation splits off the
requested prefix. Deallocation merges at most two neighboring runs using the
boundary lengths. These operations have bounded work independent of heap
size, excluding lock waits and OS calls.

Each shard keeps idle extents under its own mutex. The shards initially share
an allowance of four empty extents and unmap surplus extents immediately.
If a burst exceeds this allowance and another burst exhausts the same shard,
each additional miss permits one extra return in the same collection interval.
Only growth of a shard's reservation requires a new charge to the process-wide
counter. All shards together can reserve at most 128 extents. Their total idle
payload capacity is also bounded by 1/64 of physical memory (32 MiB if detection
fails) and 1/32 of the address space. Each collector pass unmaps idle extents
and releases the reservations. The default interval is 250 ms. The allocator
retains idle mappings only after the collector thread starts. During startup
or when collection is disabled or unavailable, it unmaps each empty extent
on return. Collector startup failure requires no cleanup of other shards.

The collector temporarily removes free runs from partially occupied extents
to discard fully contained 64 KiB intervals, including the unused suffix of
a fresh extent. It releases the shard lock during OS calls. A subsequent
allocation reactivates discarded pages as required before it publishes any
part of the run. Windows [decommits the intervals](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualfree).
Linux discards their contents with [`MADV_DONTNEED`](https://man7.org/linux/man-pages/man2/madvise.2.html).
macOS [marks them reusable](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/vm/vm_map.c#L16024-L16274),
so the physical footprint can fall while the pages appear in the resident set.

### Small allocation regions

The small allocator obtains aligned spans of one or more regions from the
shared backing pool. Each mapping reserves twice the span size to provide
alignment space. The extent records the original mapping address for release.
Stable control blocks can serve successive regions as the pool reuses or
unmaps backing storage.

The region semaphore is 32 bits so the complete value can be compared by the
supported native address-wait APIs. Its two high bits record exclusive ownership
and the shared notification obligation; the remaining thirty bits count readers.

### Layer 0 - Per Thread Stack

The Layer 0 allocator consists of a per-thread stack of memory allocation pointers per size class.

Layer 0 allocators consist of three array pointers per size class:

  - layer0_active_alloc
  - layer0_active_start
  - layer0_active_end

When allocation or deallocation from layer 0 cannot proceed because the active plate is empty or full respectively, the layer 1 exchange algorithm is activated.

### Layer 1 - Per Thread Active-Secondary Element Exchange

Layer 1 uses a stack to store recent allocations. The active plate can contain any number of allocations. Each thread also stores a secondary plate, however, the secondary plate can only be in one of three states: Full, half, or empty. When the active plate needs refill or empty, it first attempts to push or pull 1/2 of a full plate of elements from the secondary plate. This design intentionally biases the active plate towards a half-full state.

#### Layer 1 - Allocation operations:

| Secondary State    | Operation                                                |
|--------------------|----------------------------------------------------------|
| Case 1: Full       | Move half the secondary allocations to the active plate. |
| Case 2: Half-empty | Exchange active and secondary plate pointers             |
| Case 3: Empty      | Perform Layer 2 exchange, then proceed with case 1       |

#### Layer 1 - Deallocation opertions

| Secondary State    | Operation                                                               |
|--------------------|-------------------------------------------------------------------------|
| Case 1: Full       | Perform layer 2 exchange, then proceed with case 3.                     |
| Case 2: Half-empty | Exchange active and secondary plate pointers                            |
| Case 3: Empty      | Move half the allocations from the active plate to the secondary plate. |

### Layer 2 - Global Plate Exchange

Layer 2 transfers full and partial plates through the allocation class's home shard. An empty metadata request probes its preferred shard and at most one other shard. The thread rotates the second probe across successive misses. A miss permits creation of a fixed-size batch of empty plates.

Each transfer queue doubles its ring capacity up to a configured limit. With the default maximum of 256 cells, a lookup visits at most seven generations for partial plates, five for full plates and four for empty plates. Each generation permits four attempts to claim a cell. A failed payload reservation or publication sends the plate back to the region allocator. A partial plate contributes at least one address to a refill, which bounds the number of transfers by the plate capacity.

### Layer 3 - Allocation Regions Manager

Occasionally the number of full or empty plates stored in the global plate exchange may grow too large or few for the configuration of the allocator. Layer 3 consists of the allocation region manager.

An allocation region stores a header before its payload slots. The header identifies the region's control block and allocation class. The allocation bitmap of the region is stored in a side record by default and in the header when `allocator_use_dense_side_tables` is disabled. Layer 3 acquires temporary access through the control block before allocating or returning slots.

#### Layer 3 - Region Metadata

The region header contains the following metadata:

| Field | Description |
|-------|-------------|
| `region_control_pointer` | Points to the independently stored allocation region control block. |
| `class_control_pointer` | Points to immutable metadata describing the allocation class. This pointer remains unchanged while the region is assigned to that class. |
| `allocation_bitmap` | Contains atomic bitmap words identifying outstanding payload slots. Header storage and alignment padding are excluded from the allocatable slots. The header contains this field only when dense side tables are disabled. |
| `availability_state` | Contains an atomic value indicating whether the assigned region is advertised on the available list. The values are `AVAILABLE` and `UNAVAILABLE`. The control block stores this field by default; the region header stores it when dense side tables are disabled. |

Each control block remains allocated for the allocator's lifetime and remains associated with one allocation class. Control blocks are allocated in fixed chunks whose addresses remain stable. The class's availability lists index individual control blocks independently of their placement within those chunks. An allocating thread can retain a control-block pointer while another thread retires or replaces the associated region. Control-block storage remains accessible after the region is returned to layer 4 or its backing is released by layer 5.

The control block contains the following fields:

| Field | Description |
|-------|-------------|
| `access_control_semaphore` | Contains an atomic unsigned semaphore value whose high bit is `EXCLUSIVE_REQUESTED`, whose next-highest bit is `SHARED_REQUESTED`, and whose remaining bits count active shared layer-3 uses. A set `EXCLUSIVE_REQUESTED` flag with a zero reader count denotes exclusive ownership by the requesting thread. |
| `region_pointer` | Identifies the region currently assigned to the control block. A null pointer indicates that the control block has no assigned region. |
| `next` | Points to the next control block or sentinel in the containing availability list. |
| `prev` | Points to the previous control block or sentinel in the containing availability list. |

The implementation uses a 32-bit semaphore and three pointers, with target-dependent alignment padding. The control block stores the atomic availability state next to the semaphore by default. When dense side tables are disabled, the region header stores the availability state. Control-block storage chunks provide stable addresses and locality, while the intrusive links provide direct removal from availability lists.

Shared or exclusive ownership protects every access to `region_pointer`. The pointer changes only under exclusive ownership. The pointer and semaphore can therefore occupy separate fields without requiring a double-width atomic operation.

The semaphore describes active layer-3 operations. The bitmap describes slot ownership:

| Bit value | Slot ownership |
|-----------|----------------|
| `0` | The slot is available for allocation by layer 3. |
| `1` | The slot is outstanding outside layer 3, or has been claimed by a layer-3 operation preparing to publish it. |

An outstanding slot includes an allocation held by an application, a pointer cached in layers 0 through 2, or a pointer in transit between those layers and layer 3. Its bit remains set until layer 3 accepts the slot back. Allocation and deallocation within layers 0 through 2 do not update the region bitmap or semaphore. A zero semaphore count can coexist with outstanding slots.

#### Layer 3 - Dense Side Tables

The `allocator_use_dense_side_tables` option stores the allocation bitmap of each region outside the region. The option is enabled by default. The region header then contains no bitmap, and the payload begins after the remaining header fields. Disabling the option stores each bitmap and the availability state in the region header and removes the directory.

Header bitmaps occupy the same offset in every region. Regions are aligned to the region size, so the bitmap lines of all regions compete for a small fraction of the cache sets, and each region header lies on a separate page. A return in an order unrelated to allocation order then misses the cache and the translation buffer for nearly every slot. Side tables place the bitmaps of one allocation class in consecutive records, which removes both effects. The cost is two additional loads through the region directory for each return that reaches a region.

Each allocation class owns chunks of side records. A side record contains a header followed by the bitmap words of one region of the class. The record is rounded to complete cache lines, so the bitmaps of two regions share no cache line. The header holds the control-block pointer of the region. The pointer is assigned during region initialization, before the record is published, and remains constant while the region is assigned. A chunk occupies one allocation region obtained from layer 4 and stores its header after the region header. Records that were never issued follow the issued prefix of a chunk, and the indices of returned records form a stack in the chunk header. The class mutex protects the chunk list and every chunk header. The class links the chunks that can supply a record.

Region initialization assigns a cleared record to the region while the initializing thread holds exclusive access through the control block. A class without a chunk that can supply a record obtains one region from layer 4 outside the class mutex. Retirement returns the record to its chunk under the same exclusive access. A chunk without assigned records is released to layer 4 when another chunk of the class can supply a record. Each class therefore retains at most one unused chunk, and a released chunk is recycled, purged, and unmapped by the layer 4 policies that apply to every region.

The region directory maps a region number to the side record of that region. The region number is the region address divided by the region size. The directory is an array of leaf pointers indexed by the high bits of the region number; each leaf contains one atomic record pointer per region number in its range. The array is mapped at the first registration and remains mapped. Layer 4 registers every backing extent in the directory before issuing a region of that extent and removes the registration before unmapping the extent. Registration maps the covering leaf on first use and counts the registered extents of the leaf. Removal of the last registered extent unmaps the leaf. The directory mutex protects the leaf pointers and the extent counts. An extent above the address range covered by the directory fails registration, and the extent is not used.

A thread that returns a slot reads the leaf pointer and the record pointer without the directory mutex. The slot belongs to a registered extent, so its leaf remains mapped, and the record pointer of its region was published before the slot was issued and changes only at retirement. A returned slot reached the returning thread through operations that synchronize with the initializing thread. Relaxed atomic loads therefore observe the published pointers. Paths that hold region access locate the bitmap through the same directory lookup.

A return that requires region access reads the control-block pointer from the header of the side record and the availability state from the control block. The emptiness check uses the slot count of the allocation class, which is a compile-time constant of the return path. Such a return therefore reads no memory of the region. Only availability publication and retirement, which occur once per transition of a region, read the class pointer in the region header.

#### Layer 3 - Availability Lists

Each allocation class owns one list mutex and three intrusive doubly linked lists with circular sentinel heads:

| List | Membership |
|------|------------|
| Available | Contains control blocks whose assigned regions are advertised as candidates for slot allocation. |
| Fully issued | Contains control blocks whose assigned regions have been withdrawn from allocation search after a protected check found every valid slot outstanding. |
| Detached | Contains control blocks whose region pointers are null and which can receive replacement backing from layer 4. |

Each published control block belongs to one list. A refiller reserves the first available control under the class mutex by unlinking it and clearing both links. If the available list is empty, the refiller reserves the first detached control instead. If both lists are empty, the refiller creates a fixed-size chunk of controls, keeps the first control and publishes the others on the detached list.

The class mutex protects all list links and the reservation check. The refiller releases the mutex before waiting for exclusive access to the reserved control. Other refillers can reserve the next head independently. The refiller reads the region pointer only after acquiring exclusive access.

A reserved region retains its `AVAILABLE` state until publication. A return that completes during the reservation can clear slots without linking the control a second time. If the last return attempts retirement, the retiring thread checks the links under the class mutex and leaves the backing assigned when the refiller holds a reservation.

After claiming slots, the refiller publishes the control on the fully issued list if all valid bits are set or at the head of the available list otherwise. It updates `availability_state` with release semantics under the class mutex and releases exclusive access after unlocking. A return that opens capacity in a fully issued region moves the control to the available list before releasing shared access.

Selection takes O(1) work per region. Each successful reservation supplies at least one slot or the refill reports allocation failure. Filling P vacant plate entries examines at most P regions and at most W bitmap words per region. For fixed plate capacity, word width and region geometry, this bounds the work independently of the number of regions in the class. The bound excludes synchronization delays and operating system work.

#### Layer 3 - Shared Access

A thread acquires one shared use by performing a compare-and-exchange from an observed semaphore value `n` to `n + 1`. The increment is permitted only when `EXCLUSIVE_REQUESTED` is clear and the reader count is below its maximum representable value. The reader count is extracted with `READER_COUNT_MASK`, which excludes both flag bits. The increment cannot carry into either flag bit. A failed compare-and-exchange does not acquire shared ownership, and a retry uses the newly observed semaphore value.

A successful shared acquisition uses acquire semantics. The thread reads `region_pointer` only after acquisition. The thread completes all accesses to the region before releasing its shared use through an atomic decrement with release semantics. A decrement preserves both flag bits. Exclusive access begins only after the requesting thread observes a zero reader count with acquire semantics, and exclusive release exchanges the semaphore with zero using release semantics and returns the previous flag values. These operations synchronize region initialization and completed shared accesses with subsequent ownership acquisitions.

A thread returning an outstanding allocation can obtain the control-block pointer from that allocation's region header. The allocation's set bitmap bit prevents retirement while the thread reads the header and acquires shared access. If the exclusive-request flag prevents shared acquisition, the returning thread follows the shared-request and notification protocol while retaining ownership of the outstanding slot. The bit remains set until the slot is returned, either through a return without region access as specified for the in-region deallocator or after shared access has been acquired. The protected region pointer therefore continues to identify the region containing that valid outstanding allocation.

#### Layer 3 - Shared Requests and Notification

A shared-access attempt blocked by `EXCLUSIVE_REQUESTED` sets `SHARED_REQUESTED` before waiting. The thread performs a compare-and-exchange from the observed semaphore value to that value with `SHARED_REQUESTED` set, preserving the exclusive-request flag and reader count. This operation uses relaxed memory ordering and does not acquire region access. If both flags are already set, no additional write is required.

A failed compare-and-exchange rechecks the newly observed value. If `EXCLUSIVE_REQUESTED` remains set, the attempt retries or observes an already-registered shared request. If the exclusive-request flag has cleared, the thread retries shared acquisition. An unconditional atomic OR is not permitted because it could set `SHARED_REQUESTED` after exclusive release. The shared-request flag remains set until exclusive release, even if a requesting thread abandons its wait.

Waiting uses the platform's atomic compare-and-wait abstraction on the independently stored control block. Registration for an OS wait verifies that the semaphore still equals the expected value with both flags set, atomically with respect to sleeping and notification. If the value has changed, the operation returns without sleeping. The platform abstraction must preserve this guarantee for the complete semaphore value. A separate load followed by an unconditional OS wait does not satisfy the protocol.

On return from a wait, including a spurious wakeup, the thread retries shared acquisition. If an exclusive request still blocks acquisition, the thread registers `SHARED_REQUESTED` again before waiting. Notification does not grant region access; only successful shared acquisition with acquire semantics grants that access.

Exclusive release atomically exchanges the semaphore with zero using release semantics. If the returned value contains `SHARED_REQUESTED`, the releasing thread performs an OS notify-all through the platform abstraction for that control block after the exchange. Notification wakes all registered shared waiters because one shared acquisition does not transfer responsibility for waking the others. A shared request registered before release is captured by the exchange; a waiter registering after release must recheck the semaphore and either acquire shared access or register against a subsequent exclusive request.

`SHARED_REQUESTED` records a notification obligation rather than a waiter count. A set bit may result in notification when no waiter remains. A clear bit permits exclusive release to omit the OS notification. The bit does not change reader-count tests, exclusive ownership, or bitmap validation. The control block remains accessible through notification even if the exclusive operation has returned the region's backing to layer 4.

#### Layer 3 - In-Region Allocator

The in-region allocator operates while holding exclusive access to the reserved control. It selects clear bits representing payload slots and claims them with an atomic compare-and-exchange on the containing bitmap word. A successful claim uses acquire-release semantics and preserves unrelated bits. If the word changes before the claim succeeds, the allocator retries against the updated word. Only successfully claimed slots are published to a plate or another recipient.

When the last claim fills the plate, the refiller checks the remaining valid bits until it finds a vacancy or establishes that the region is full. This check covers an exact fit between the plate and the available slots. A return that bypasses shared access can only clear bits in a partially occupied word and must leave that word nonempty.

#### Layer 3 - In-Region Deallocator

The caller owns every returned slot exclusively, including removal of its pointer from any cache or plate that could otherwise issue it. The in-region deallocator groups the returned slots by bitmap word and first attempts to return each group without region access. The remaining groups are returned under one shared access.

A return without region access is a compare-and-exchange on one bitmap word that clears the returned bits with release semantics and preserves unrelated bits. The exchange is attempted only when the observed word is not full and at least one bit of the word remains set after the return. A full word has every bit that corresponds to a payload slot set; the final word of a region can contain fewer payload slots than bits. The deallocator retries a failed exchange once with the updated word before acquiring shared access. The returning thread reads no other region metadata on this path. Slot geometry is a compile-time property of the allocation class, so the word and bit of a slot are computed from the slot address alone.

The return without region access is valid for the following reasons. The returned slots keep their bits set until the exchange succeeds, an occupied slot prevents retirement, and the successful exchange is the final access of the returning thread to that word. A returning thread that still owns slots in other words of the region remains protected by those slots. A fully issued region has every word full, so a return that does not start from a full word cannot require availability publication. A word that retains a set bit keeps the region nonempty, so the return cannot require retirement. The exchange establishes both conditions atomically with the update. A return without region access preserves both the fullness and the emptiness of the word, so the refiller can use the result of its final observation for publication.

A group whose word is full, or whose return would clear the last set bit of its word, is returned under shared access. The deallocator clears the corresponding bits with atomic read-modify-write operations using release semantics and preserving unrelated bits. Slot claims that observe cleared bits acquire the preceding return operation's writes.

After clearing bits under shared access, the deallocator reads `availability_state` while retaining shared access. If the state is `AVAILABLE`, the return requires no list operation. If the state is `UNAVAILABLE`, the deallocator acquires the list mutex and rechecks the state. If the region remains unadvertised, the deallocator moves its control block from the fully issued list to the available list and stores `AVAILABLE`. It then releases the list mutex. Concurrent return operations that find the transition already completed perform no additional move. Publication finishes before shared access is released, so a completed return cannot leave newly available capacity hidden by an earlier fullness observation.

A plate is drained from its final entry. An entry whose neighbor in the plate belongs to another region is returned individually without region access when the conditions above hold. Consecutive entries of one region, and entries that require region access, are returned as one group.

On x64 targets, a locked bitmap update delays the cache misses of the updates that follow it. The drain therefore examines at most sixteen final entries of a plate and treats the plate as scattered when they address at least eight distinct regions. A scattered plate is drained in chunks of sixty-four entries with two passes per chunk. The first pass locates and loads the bitmap word of every entry in the chunk, so the cache misses of the chunk are outstanding together. The second pass returns the entries and uses each loaded word as the initial observation of its compare-and-exchange. A stale observation permits one retry with the current value. Each entry keeps its region assigned until its own exchange succeeds, so the located words remain valid for the whole chunk. Plates in allocation order and plates that alternate between a few regions are not scattered and use the single-pass drain. Other targets always use the single-pass drain.

One shared use can cover multiple returns to the same region. Shared access protects the region while the deallocator finishes its metadata accesses, including after the last outstanding bit is cleared. The deallocator checks for an empty region only after a return under shared access, because a return without region access cannot empty a word. The deallocator completes those accesses before releasing its shared use. A subsequent retirement request uses the same exclusive-access protocol as withdrawal and backing assignment.

#### Layer 3 - Exclusive Access and Retirement

The semaphore reserves its high bit for `EXCLUSIVE_REQUESTED` and its next-highest bit for `SHARED_REQUESTED`. `READER_COUNT_MASK` selects the remaining bits. The maximum shared count is the value of that mask. These flags reduce the maximum shared count without adding a control-block field. All reader-count tests, including the exclusive drain check, mask out both flags.

| `EXCLUSIVE_REQUESTED` | Reader count | Access state |
|--------------|--------------|--------------|
| Clear | Zero or greater | Shared acquisition is permitted below the maximum reader count. |
| Set | Greater than zero | One exclusive requester owns the request; existing readers are draining. |
| Set | Zero | The requester may begin exclusive access after an acquire observation. |

A thread releases every shared use it holds on the control block before requesting exclusive access. It requests access by performing a compare-and-exchange from a flag-clear value `n` to `EXCLUSIVE_REQUESTED | n`, preserving the observed reader count. A failed compare-and-exchange retries against the newly observed value. If the flag is already set, the thread does not own the request and cannot enter exclusive access or release the semaphore. A refiller retries acquisition on its reserved control outside the list mutex.

The successful requester owns the request until exclusive release. Setting the flag uses acquire semantics. Once the flag is set, new shared acquisitions fail and existing readers complete their accesses and decrement the count with release semantics. The requester polls outside the list mutex, with backoff, until an acquire load observes a zero count. Shared-release decrements do not provide OS notification for this drain. A successful request compare-and-exchange that observes zero readers provides the required acquire observation immediately. Only the requesting thread may proceed with exclusive access; another thread observing a set flag and zero readers does not acquire ownership.

The requester completes the exclusive operation and atomically exchanges the semaphore with zero using release semantics on every exit path. This exchange clears both flags and releases ownership in the same atomic operation. If the returned value contains `SHARED_REQUESTED`, the releasing thread performs the OS notify-all required by the shared-request protocol. The request remains owned while readers drain and cannot be abandoned. Shared operations do not wait for exclusive access while retaining a shared use on that control block. Progress requires existing readers to finish and the requester to be scheduled; new readers cannot extend the drain after the flag is set.

Exclusive ownership prevents new shared acquisitions and establishes that no shared users remain. Retirement then proceeds as follows:

1. The exclusive owner reads `region_pointer`. If the pointer is null, the owner releases exclusive ownership without a region handoff.
2. The owner rechecks all valid bitmap entries. If any slot remains outstanding, the owner aborts retirement and releases exclusive ownership.
3. The owner saves the region address and all information required for the layer-4 handoff in storage outside the region.
4. The owner acquires the list mutex and checks the control block's links. If a refiller has reserved the control, the owner releases the mutex and exclusive access and ends retirement. Otherwise, the owner sets the availability state to `UNAVAILABLE`, clears `region_pointer`, moves the control to the detached list and releases the mutex.
5. The owner returns the saved region to layer 4 outside the list mutex. The handoff permits immediate reuse or release of the region's storage.
6. The owner releases exclusive ownership and performs any required OS notification through the independently stored control block. The owner performs no further accesses to the returned region. A thread that selected the detached control block during the handoff acquires exclusive ownership before attempting to assign new backing.

The exclusive recheck accounts for claims and returns that complete between the initial empty-bitmap observation and exclusive acquisition.

### Layer 4 - Allocation Region Control Layer

Layer 4 supplies regions from partial, retained and purged extents. On return, each newly idle extent can displace at most one retained extent for purging. Each purged extent can displace at most one purged mapping for release. Each list admits an extent if it fits within the byte limit or replacing the oldest member creates enough space. Otherwise the incoming extent bypasses that list. Each admission restores the byte bound before releasing the pool mutex. The caller performs OS work on private extents outside the mutex.

For a fixed allocator configuration and host topology, small and medium allocation and deallocation perform O(1) allocator work with respect to heap size. This bound excludes lock waits and the time spent inside OS calls. First use initializes topology and per-shard storage. Collector passes and thread shutdown perform separate maintenance work.

Layer 4 receives a region after its previous control block has been detached by setting that block's region pointer to null. The previous control block retains its original class association and lifetime. Reassigning the region to another class replaces the region header's control-block and class-control pointers with those of the destination class.

#### Layer 4 - Region Assignment and Publication

A refiller with exclusive access to a reserved control whose `region_pointer` is null requests backing from layer 4 outside the list mutex. If assignment fails, the refiller restores the control to the detached list before releasing exclusive access. Successful assignment proceeds as follows.

1. The thread initializes the region header with the destination control-block pointer and class-control pointer.
2. The thread initializes the bitmap with the slots claimed for the requesting plate and writes their addresses into the plate.
3. The thread stores the region pointer and publishes the control under the class mutex on the fully issued or available list according to the number of slots claimed.
4. The thread releases the list mutex, then releases exclusive ownership with release semantics.

A subsequent shared acquisition observes the initialized region through the control block. A thread delayed before acquisition therefore observes either a null pointer or a currently assigned region of the same class. The class association of the control block remains unchanged even when successive backing regions have different addresses.

### Layer 5 - Mapping Control Layer

The mapping control layer is the final layer between the application and the operating system. It manages the mapping of pages and regions.
