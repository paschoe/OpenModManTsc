# OpenModManTsc glossary

Domain language for the existing Open Mod Manager application and its Train Simulator Classic adaptation.

**Mod Hub**:
A user-managed collection of Mod Channels with its own `hub.omx` configuration.
_Avoid_: Library root, Profile

**Mod Channel**:
A configuration connecting a Package library to one target installation, with its own backup location and settings.
_Avoid_: Game profile, activation profile

**Mod Package**:
A versioned add-on stored as a directory or `.ozp` archive, with an OMM identity, dependency declarations, and payload files.
_Avoid_: Modkit (prototype-only term), immutable content-addressed manifest

**Package identity**:
The OMM package identifier parsed from its filename or directory name, including an optional version.
_Avoid_: Manifest-content hash

**Preset**:
A named OMM apply sequence containing per-Channel `setup` lists of Package identities and hashes.
_Avoid_: Flat ordered list of prototype Modkits, route/scenario Profile

**Backup**:
The per-Package record and stored original content used to restore files replaced or added during installation.
_Avoid_: Reference snapshot, global content-addressed state database

**Overlap**:
A target path supplied by more than one installed Package. OMM records overlap relationships so restoration can recover the preceding content.
_Avoid_: Per-file override, Preset-order-only resolution

**External change**:
A difference between a managed target file and the content OMM recorded or installed. Handling this safely is a migration requirement, not yet an implemented OMM policy.
_Avoid_: Global exclusion, game-mutable file classification

**Creation review**:
The proposed before/after workflow for selecting the Added, Modified, and Deleted files belonging to one add-on. Unwanted files may be omitted locally; this is not yet implemented in the OMM GUI.
_Avoid_: Global whitelist/blacklist, automatic ownership inference

**Canonical Package hash**:
The OMM identity hash of the exact original Package filename encoded as UTF-16LE, independent of the host's `wchar_t` representation. It is distinct from a file-content checksum.
_Avoid_: Case-folded hash, normalized-path hash, payload hash

**Path collision**:
Two distinct original Package or payload paths that have the same deterministic simple-case-folded, separator-equivalent collision key. It is an ambiguity to reject, not an intended **Overlap**.
_Avoid_: Silent case folding, automatic renaming, Unicode normalization
