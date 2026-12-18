# tools/sdk - offset pinning against a dump

Two stdlib-only Python scripts. The overlay itself stays offline; the dump is
build-time input only.

1. `python tools/sdk/fetch_dump.py`
   Fetches the HyperSDK dump parts (`meta`, `classes`, `structs`, `enums`,
   `functions`) of the newest rob-run upload into `tools/sdk/cache/<upload>/`
   (gitignored). Before writing anything it proves the upload belongs to the
   binary pinned in `HK/SDK/RobRunSDK.h`:

   * `meta.game.exe_sha256` == `kGameAssemblySha256`
   * `meta.game.pe_timestamp` == `kPeTimestamp`
   * `meta.game.pe_size` == `kPeSizeOfImage`
   * `meta.game.metadata_version` == 39

   Any mismatch aborts unless `--allow-mismatch` is passed, so a stale or
   swapped upload cannot poison the header. `provenance.json` records upload id,
   build, hashes and part sizes.

2. `python tools/sdk/check_offsets.py`
   Read-only comparison. Header namespaces resolve to dump classes (member
   overlap plus namespace votes from the TypeInfo globals), then every constant
   is reported as `OK`, `MOVED`, `GONE`, `AMBIGUOUS`, `NO-CLASS`, `ALIAS`,
   `BASE` (generic base without expanded offsets) or `KEPT` (intentionally
   retained). Default scope is what `HK/**` actually consumes; `--all` covers the
   whole header. Exit code is non-zero on any drift, so it works as a gate.

   * `--apply` rewrites moved values into the header (review with `git diff`)
   * `--suggest` shows which member still sits at the old offset
   * `--emit <Class>` prints a paste-ready block for one class

Renames live in the `ALIASES` table, "stays as is" in `KEPT`. Both are explicit
so every deviation from the dump is auditable.

Typical re-pin after a patch: measure the fingerprint on the gaming PC, update
`kPeTimestamp`/`kPeSizeOfImage`/`kGameAssemblySha256`, `fetch_dump.py`, then
`check_offsets.py --all` until `GONE=0 MOVED=0`, build, smoke test.
