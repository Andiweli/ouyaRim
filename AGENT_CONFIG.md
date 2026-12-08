# Agent execution configuration

Read at the start of every session and between major development batches. Edit the YAML (or tell the
lead "Switch to SOLO/ECONOMY/PARALLEL/ULTRA mode", "Disable subagents", "Use maximum parallelism");
changes apply at the next safe scheduling boundary (running agents finish or checkpoint first).

```yaml
execution_mode: ECONOMY
parallel_agents: true
max_concurrent_agents: 3  # user, 2026-12-09: "Parallel agents can go up to 3"
parallel_research: true
parallel_implementation: true
parallel_testing: true
independent_code_review: true
continuous_execution: true
require_milestone_approval: false
use_git_worktrees: true
```

| Mode | Concurrent agents | Behaviour |
|---|---:|---|
| SOLO | 0 | Lead performs all work |
| ECONOMY | 1–2 | Delegate only high-value independent tasks |
| PARALLEL | 3–5 | Parallel research, implementation and testing |
| ULTRA | 6–8+ | Maximum productive parallelism |

`parallel_agents: false` disables all delegation regardless of mode.

**User rule (2026-12-08): emulator audio must never be audible.** The user works in meetings next to these runs.
Launch Vita3K only through `scripts/vita3k_run.sh` (private config copy, `audio-volume: 0`) or, for the hwsim fork,
`hwsim/tools/hwsim-run` with a muted config. Never raise `audio-volume` in any Vita3K config.

## How delegation actually runs (tooling facts)
- Children are launched with T3 `delegate_task` (Claude provider), `isolation: worktree`, each on its own
  branch created from `main`. The lead merges branches into `main`.
- Opus for architecture-heavy work (GXM renderer, converter, streaming); Sonnet for well-scoped work.
- Children must commit to their own branch, never touch files outside their ownership list (see
  TASK_GRAPH.md), and report: changes, files, tests, measurements, issues, integration needs, next task.
