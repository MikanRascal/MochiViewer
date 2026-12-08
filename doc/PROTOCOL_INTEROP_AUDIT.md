# Protocol interoperability audit (#1694, #1695, #1696)

Implementation is authoritative for the existing position and weather behavior below. The older
notes described superseded defaults or used imprecise units; changing those behaviors would
change users' privacy choices or existing parcel weather. This audit corrects the descriptions.

| Subject | Authoritative choice | Evidence |
|---|---|---|
| Position privacy | `SLPosSyncShare` and `SLPosSyncReceive` persist and default off; receive off requests and applies no streams | `app_settings/settings.xml`, `slpossync.cpp`; `pos-sync` fixtures/source guards |
| Snowfall maximum | 3600 cm/h; visual snowfall has its own lower saturation threshold | `SLWeather::kSnowFallMax`, parser clamp in `slweatherregion.cpp` |
| Lightning precipitation | `clamp(rain + 0.3 * snow, 0, 1)` in the strike rate | `strikeRate` in `slweather.cpp` |
| Wind direction | Wrap modulo 360, including negative angles; do not clamp | `SLWeatherRegion::parseTag` and `formatTag` |
| Shared snow units | `depth` metres, `rate` metres/hour, `since` whole UTC seconds | `parseTag`, `formatTag`, `weather_region_protocol.md` |

Consent and AO need intentional protocol changes rather than just corrected prose:

- Consent v3 emits `R3|<target>|<nonce>` and `Accept3`/`Deny3`/`Stop3` buttons. The nonce is fresh
  per request, eight OpenSSL `RAND_bytes` bytes represented as 16 lowercase hex digits. All 64
  bits come from the CSPRNG; no UUID bits are used. `LLUUID::generate` hashes time, node and
  clock data with XXH128, so taking a UUID slice would not establish unpredictability. RNG
  failure emits no request. The existing viewer -> llcorehttp -> ll::openssl link chain supplies
  crypto on supported platforms; Windows already links bcrypt/Crypt32/ws2_32. No dependency is added.
  [OpenSSL's RAND_bytes contract](https://docs.openssl.org/3.0/man3/RAND_bytes/) specifies automatic
  OS entropy seeding on Unix-like platforms and Windows, and a return value of 1 on success.
  Both 0 and -1 fail closed here.
- A button's tag is the first eight SHA-256 digest bytes of the exact ASCII string
  `Slipstream pose consent v3|<poser>|<nonce>`, rendered as 16 lowercase hex digits. `<poser>`
  is the canonical lowercase 36-byte UUID from the simulator-verified sender/OwnerID; `<nonce>`
  is the fresh lowercase 16-hex R3 nonce. The fixed lengths and domain separator make the encoding
  unambiguous. Another poser copying the public nonce derives a different tag, including at a
  receiver that missed the first R3. The private helper command is `ask3|<target>|<nonce>|<tag>`;
  it announces the raw nonce in R3 and uses the bound tag in both request and stop dialogs.
  The tag is public and truncated to 64 bits, not a secret MAC: generic collision work is about
  2^32 trials and targeted preimage work about 2^64; legacy acceptance still has its weaker tag.
  Matching remains bound to the answering avatar, an unexpired request, and uniqueness. Consumed
  requests cannot be replayed locally, but newly arriving receivers do not have global replay history.
- The longest button is `Accept3 ` plus 16 hex digits: exactly 24 ASCII bytes. R1/short-tag
  answers remain accepted only for unambiguous, unexpired legacy requests. A legacy answer cannot
  downgrade a v3 request. New requests do not emit weak legacy fallbacks. Old bridges ignore R3;
  old Slipstream targets with short-tag-only dialog filtering must update. Current helpers accept
  the private legacy `ask` command, but the viewer emits `ask3` only after the source-hashed helper
  passes readiness. Invalid helper commands report the target error; missing/outdated helpers
  return the existing unavailable/starting reason.
- Every remote-target grant expires 90 seconds after the last verified Accept or avatar G1.
  Locally accepted grants to pose our own avatar are authoritative until stopped or the avatars
  leave. G1 renewals use avatar shouts (100 m), not region-wide chat. The existing confirm-channel
  dialog/text-box drop is retained and pinned by a source guard.
- Pose payloads remain P1. The separately coordinated validator rejects zero flags, validates
  before motion mutation, applies multipart F/D atomically, and orders completed F/D/X by U16
  half-range arithmetic. Gaps are legal because pose sequence numbers span targets; L has an
  independent counter. An X retains a bounded stop tombstone until ordinary 75-second expiry.
  A completed newer D overtaking an unfinished F or D invalidates the baseline and requests a
  full, preserving the last valid display. Partial, malformed, stale and duplicate traffic do not
  refresh valid-pose liveness. Expiry, region change and grant revocation clear ordering state.
  These receiver changes are supplied by the integrated pose-freeze base. The consent/AO series
  preserves that parser and receiver transaction unchanged; it does not duplicate the flags or
  sequence fixes. Combined receiver/consent/AO fixtures validate their integration.
- Detach stops continue the last F/D/X sequence modulo 65536, ignoring the independent L counter.
- AO protocol v2 encodes status names as percent-encoded UTF-8 and adds `set2` for encoded input.
  Legacy `set` keeps literal interpretation, including names containing percent escapes. Numeric
  invalid channels get only `slao,2,error,invalid_channel` on channel 1397510209. Errors share the
  status reply budget, carry no request text or private names, and have no correlation identifier.
  Scripts must filter avatar identity and avoid automatic retries or command echo loops.

The matching website developer pages are `pose-sharing.md`, `bridge.md`,
`client-ao-commands.md`, `parcel-weather.md` and the developer index. `position-sync.md` already
states the implemented off defaults. Deployed publication must be verified separately from the
website repository; HTTP 403 prevented checking the published site during this audit.

Regression commands (standalone CPU fixtures and source checks; no viewer build):

```sh
nice -n 19 python3 -I scripts/check/run.py --only pose-consent --only ao-wire --only pos-sync --only protocol-docs --only win-macros
```

`protocol-docs` optionally accepts `--opt website_root=/path/to/owned/website/worktree` to check
cross-repository documentation consistency without building the site.
