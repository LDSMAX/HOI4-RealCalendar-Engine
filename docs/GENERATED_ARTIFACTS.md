# Generated Reverse-Engineering Artifacts

The full local disassembly is intentionally not committed to the source
repository.

The following local archive can be kept outside source control:

```text
docs/generated/reverse_artifacts.tar.xz
```

It contains:

```text
full_disasm.txt
date_write_hits.txt
```

Archive details:

| Item | Value |
|---|---|
| Archive size | `48,471,680` bytes |
| Uncompressed input size | `642,569,565` bytes |
| Archive SHA-256 | `F3A57062ABEE1750EF8AE1A9238E10A907AFA8067EE704A8BBE50D027862FE07` |
| `full_disasm.txt` SHA-256 | `EF87436222EFEFF2F561FE95B645823E6B7EA5C48AD270B1EA8A972A8620BB07` |
| `date_write_hits.txt` SHA-256 | `5CEF03E17C4B02A98900A60D661DCAFBFB5601343941A2E98FB90F06D6DDE46C` |

Extract on demand:

```powershell
New-Item -ItemType Directory .\docs\generated\extracted -Force
tar.exe -xJf .\docs\generated\reverse_artifacts.tar.xz `
  -C .\docs\generated\extracted
```

The archive is ignored by `.gitignore`. Delete it if local reverse-engineering
history is no longer needed; it is not required to build or run the probe.
