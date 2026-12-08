# Networking epic #1724 — delivery states

Branch `net/integrate2`, base main-all `31d11428a2`. Required combined gates
passed: full source stage 313 checks (311 PASS, two warnings, zero failures),
real GCC16 -Werror library builds, and local delaying-proxy safety tests.
Warnings: missing local NVIDIA application ID and stale XUI lookup-name index.
See `agents/codex_net_integrate2_report.md` and `agents/net_integrate2_validation.json`.

| Ticket | State |
|---|---|
| #1725 | READY / previously integrated: instrumentation; runtime baselines remain owner measurements. |
| #1726 | READY / previously integrated: event poll. |
| #1727 | READY / previously integrated: completion lane. |
| #1728 | READY / previously integrated: policy classes. |
| #1729 | READY / previously integrated: method/send-evidence retry. |
| #1730 | READY / previously integrated: timeouts and keepalive. |
| #1731 | READY / previously integrated: seed client. |
| #1732 | READY: event-driven single-multi poll/wakeup core, after separately recorded interim. |
| #1733 | READY build trials: A default, B/C/D opt-in at build time; live CDN/performance/connection-stream promotion gate still owed. |
| #1734 | READY: bounded admission, re-derivable fetch state, retained write sources/cursors and caller closure. |
| #1735 | BLOCKED measurement gate; UDP RTO trial not merged or promoted. |
| #1736 | BLOCKED promotion gate; existing throttle trial remains separate and unpromoted. |
| #1737 | READY / previously integrated plus bounded generic HTTP source follow-up. |
| #1738 | READY / previously integrated: capability URL privacy. |
| #1739 | BLOCKED live-consumer retirement gate; LLPumpIO/LLHTTPNode retained. |

No runtime performance improvement is claimed. No viewer/GPU/box run, production
write test, push, tag, Forgejo write or foreign-worktree edit. All worker code
assignments were Sol/high. Private audit section 6 was not reproduced.
