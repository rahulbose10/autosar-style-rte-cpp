# Validator rules

Each finding prints as `severity rule path: message` with a one-line hint.
"AUTOSAR" means the rule follows the RTE specification. "Project" means it is
a choice made for this project.

| Rule | Check | Severity | Source |
|:--|:--|:--|:--|
| V1 | Both ends of a connector use the same interface | error | AUTOSAR |
| V2 | A client R-port has at most one server connector | error | AUTOSAR |
| V3 | An R-port with no connector | warning, error with strict | AUTOSAR (strict check is optional in the spec) |
| V4 | Several senders feeding one last-is-best receiver | warning | Project policy |
| V5 | A runnable that no RTE event starts | warning | Project |
| V6 | An event with no task mapping. An unmapped OperationInvokedEvent is allowed if the server allows concurrent invocation or all callers run in one task | error | AUTOSAR, with a project rule for the direct-call case |
| V7 | Data a runnable receives that no connected sender writes | warning | Project |
| V8 | Queue length below 1, or a TimingEvent period not greater than 0 | error | AUTOSAR |
| V9 | A TimingEvent period that differs from the cycle of the alarm activating its task | error | Project |

Checking that a task's work fits inside its period needs measured execution
times, so it is not a validator rule.
