## Summary

<!-- What does this PR do? Reference the issue: Closes #XXX -->

## Changes

<!-- List the main changes -->

-

## Checklist

- [ ] `make lint` passes
- [ ] `make build` passes (PlatformIO)
- [ ] `make test-native` passes (if native tests exist)
- [ ] README updated (if adding/changing public API)
- [ ] Examples added/updated (if applicable)
- [ ] New driver: every item of [Adding a driver](https://github.com/steamicc/arduino-steami-lib/blob/main/CONTRIBUTING.md#adding-a-driver) is there
- [ ] Commit messages follow conventional commits format

## Hardware validation

<!--
Required before merge when the PR changes what runs on the board: lib/**/src, tests/hardware,
tests/integration or tests/qualification. No board at hand? Say so here: someone else can run
the tests on your branch before the merge.
Otherwise (documentation, comments, examples only, tooling), replace this section with "N/A".
-->

Board release tested (V1a, V1b or V1c):

- [ ] `make test-hardware/<suite>`, summary:

```text

```

- [ ] `make test-integration/<suite>`, summary (or N/A):

```text

```

- [ ] `make qualify-<driver>`, path of the log in `logs/qualification/` (or N/A):
