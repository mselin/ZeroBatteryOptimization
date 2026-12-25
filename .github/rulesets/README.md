# Repository rulesets

GitHub does not read these files by itself. Import them once under
**Settings → Rules → Rulesets → New ruleset → Import a ruleset**.

| File | Effect |
| --- | --- |
| `protect-main.json` | `main` cannot be deleted or force-pushed; changes need a pull request with resolved review threads and green `build`, `package`, `format` and `guards` checks |
| `protect-release-tags.json` | `v*` tags cannot be deleted or moved once created |

Notes:

- `protect-main.json` includes the pull request rule, so an older ruleset that
  only requires pull requests can be removed after the import.
- Creating a `v*` tag stays allowed: the release job in `ci.yml` creates the tag
  itself. Only deleting and moving are blocked.
- The check names are the job names in `.github/workflows/ci.yml`. If a job is
  renamed there, change it here and in the ruleset too, or pull requests will
  wait for a check that never reports.
- `integration_id` 15368 is GitHub Actions, so only Actions can satisfy the checks.
- A check added to `protect-main.json` is required only after the file is imported
  again, and the import comes after the pull request that adds the job is merged:
  before that, every other pull request would wait for a check that never reports.
