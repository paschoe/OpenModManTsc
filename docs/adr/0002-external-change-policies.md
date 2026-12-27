# Superseded: prototype external-change policies

Status: superseded by [0003 — Reuse Open Mod Manager and port its GUI](0003-reuse-openmodman-and-port-gui.md).

This ADR described behavior of the rejected `src/tsc` prototype, not the legacy OMM application. Legacy OMM does not currently implement these per-path Ask/Keep/Replace policies.

The safety requirement remains: activation or restoration must not silently overwrite or delete unexpected external content. The known prototype discrepancy—a no-op restore/removal could consume a saved Replace decision—is migration evidence only. Any external-change design for OMM needs a new ADR and fixture tests at the OMM Package/Channel seam.
