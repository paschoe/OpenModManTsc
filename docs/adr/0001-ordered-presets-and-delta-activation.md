# Superseded: ordered prototype Presets with delta activation

Status: superseded by [0003 — Reuse Open Mod Manager and port its GUI](0003-reuse-openmodman-and-port-gui.md).

This ADR described the rejected parallel `src/tsc` prototype. Its flat ordered Modkit Presets, content-addressed state, and final-state delta activation are not the current implementation direction and must not be presented as OMM behavior.

The prototype was removed after the OMM portability foundation was established. Its implementation remains recoverable from Git history. Useful safety cases may be ported into the existing OMM Package/Preset/Backup workflows through explicit decisions; the prototype storage and manager must not become a second production mechanism.
