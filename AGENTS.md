# Repository instructions

Use the installed `codebase-memory` skill and codebase-memory-mcp for structural exploration, pre-edit impact analysis and pre-commit review.

- At session start, match the checkout root with `list_projects` and check `index_status`. If missing, stale or unwatched, call `index_repository` through the active MCP session with this checkout's absolute path and project name. Verify the index is ready and watched. Recheck after branch changes.
- Before editing existing code, locate affected symbols with `search_graph` and trace callers with `trace_path` using inbound direction and risk labels. Check outbound dependencies where relevant. Report affected callers, execution paths and risk. Warn before high or critical risk edits.
- Verify coverage with `check_index_coverage` for the relevant paths. Treat missing callers, unresolved callbacks, stale data and partial results as uncertainty. Check source and registrations directly, especially Windows callbacks, virtual calls and macros. Confirm concurrency-sensitive behavior with source, compiler diagnostics, the compilation database and runtime tests.
- Before committing, inspect the staged diff and run `detect_changes` with impact scope and inbound direction against the intended baseline. Review the affected symbols and modules, follow pagination and resolve incomplete results before committing. Run relevant tests and disclose any verification limits.
