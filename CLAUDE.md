# ESP32 weather station

## Refactoring

Refactor sensibly, only where you are already working:

- When a change touches a function, improve that function if it needs it: clearer names, removing duplication or dead/unreachable checks, splitting it if it has grown too long, fixing obvious smells in the lines you work with.
- Do not refactor code the task does not touch: no drive-by cleanups of other functions, files, or project-wide style, even if they would benefit. Mention them to the user instead if they matter.
- Keep refactoring proportional to the change. A one-line fix does not justify rewriting the whole function; a substantial change to a function does justify bringing it up to standard.
- Behavior must stay the same unless the task is to change it. Run the build (and `pio test -e native` for AlarmController) after refactoring.

## Code review

After a non-trivial change builds, run the `code-reviewer` subagent (`.claude/agents/code-reviewer.md`) on the diff and address its findings before considering the change done.
