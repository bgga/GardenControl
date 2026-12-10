# cJSON 1.7.19 (host builds only)

- Upstream: https://github.com/DaveGamble/cJSON, tag v1.7.19.
- Copied unmodified from the ESP-IDF v5.5.6 submodule `components/json/cJSON`
  (commit `b2890c8d76bbb64e710585ebc0a917196b9c67e7`); `cJSON.c`, `cJSON.h` and `LICENSE` are
  byte-identical to that submodule (checked with `cmp`).
- License: MIT (see `LICENSE`).
- Used only by the host build (tests, simulator). The firmware links the IDF `json` component,
  i.e. the same source.

SHA-256:

```
607e756460fa0de37d20a7a9181f2de29c97bfb7ce5a0e6c2f548243836cd852  cJSON.c
25b0145150d500498e4d209cec69c18c42cf818bffcc54690be3b895a2a16dee  cJSON.h
a36dda207c36db5818729c54e7ad4e8b0c6fba847491ba64f372c1a2037b6d5c  LICENSE
```
