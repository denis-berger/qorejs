---
description: Promote durable learnings from auto memory into ./CLAUDE.md (no commit)
argument-hint: "[optional topic to focus on]"
allowed-tools: Read, Edit, Bash(git diff:*), Bash(git status:*)
model: opus
---

# Context

Your auto memory for this project is already loaded into this context (MEMORY.md
plus any topic files). Current CLAUDE.md:

@CLAUDE.md

# Task

Consolidate the **durable** learnings from your auto memory into `./CLAUDE.md`. $ARGUMENTS

Rules:
1. **Curate, don't copy.** Only promote what is stable and reusable: architectural
   invariants, reliable build/test commands, code conventions, recurring pitfalls.
   Drop anything transient, speculative, or that you're unsure about.
2. **Nothing machine-specific or sensitive.** No local absolute paths, hostnames,
   IPs, credentials, personal test data, or secrets. This file is version-controlled
   and shared.
3. **Deduplicate.** If the information is already present (even reworded) in
   CLAUDE.md, don't add it again: merge rather than stack.
4. **Stay concise.** Keep the main file under ~200 lines, critical rules first.
   If an addition would overflow, tighten existing content instead of bloating it.
5. **No commit.** Edit `./CLAUDE.md` only. No `git add` / `git commit`.

# Output

After editing:
- Show the `git diff` of `./CLAUDE.md`.
- Summarize in 3-5 bullets what you promoted and what you deliberately left out (with the reason).
- List the auto memory entries now made redundant that I could prune via `/memory`
  — do not delete them yourself.

