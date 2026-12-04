# Chapter PalObject owner

`ChapterPalObjectOwner` owns the real session collection and its typed objects.
It uses the shared `PalObjectManager::Create/Destroy` and
`PalObjectManagerTraversal` algorithms. A current C++ map and recursive mutex
replace the private VC6 collection and lock; ObjectMemory supplies logical
identities. Registered objects own their Render and Update consumers. Mutation
and recursive dispatch reject while traversing, and exceptions release the
dispatch guard. The ordinary chapter frame and the shared 519C50 frame both
invoke the same owner; chapter world update invokes its slot-12 traversal.
The current portable chapter update is not yet the full original 519D50
dispatcher, so its ordering against every original update phase is unverified.

Live IDA xrefs checked on 2026-11-11: the 5FC4E0 singleton getter has only two
direct callers, 519CEA (world render) and 519DDE (world update). Its 5FC520
create and 5FC580 destroy functions occur as registration callbacks at 5FC4F1
and 5FC4EC respectively; 5FC5A0 is called by the create function, and 5FC620
by destroy. No direct object insertion caller was identified in this xref
set. Native M01 observation found an empty real manager, but indirect singleton
or dynamic registrations have not been excluded. The portable registry is
therefore not evidence that all original registration paths are implemented.

The focused controlled contract covers actual construction, case-insensitive
registration, distinct identities, sorted slot-8 and slot-12 dispatch, rejected
mutation during dispatch, callback failure/retry, removal and retirement. It
passed in an independent Cygwin build. The original M01 whole-frame probe must
be rerun with this owner; a controlled empty registry is not an acceptance run.
