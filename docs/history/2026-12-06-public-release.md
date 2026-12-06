# 2026-12-06: CLAUDE.md removed from history, repo made public

The owner chose to keep `CLAUDE.md` (working rules and privacy checklist) out of the public repo, including old commits.

**Before.** Full-history scan of both branches and the `esp32-complete` tag: no token-shaped strings, only placeholder MACs and LAN addresses, only noreply emails; pattern hits were code that reads `SECRET_PASS` and the scan command itself. A bundle of the old history was made outside the repo as a backup.

**Rewrite.** `git filter-repo --invert-paths --path CLAUDE.md` over every branch and the tag. `CLAUDE.md` stays on disk and is now in `.gitignore`. Every commit ID changed again (for example the license commit `95b4b7a` is now `3ac7149`). IDs quoted in the docs were remapped by matching subject and date; filter-repo rewrote IDs quoted in commit messages. IDs from before 12-04 in the 12-04 record are kept as historical.

**Published.** Both branches and the tag force-pushed; the GitHub repo switched to public.

Old commits that still hold `CLAUDE.md` may stay fetchable on GitHub by their exact ID until GitHub garbage-collects them; deleting and recreating the repo would remove them for certain. The bot token was still not revoked when the repo went public (it is not in the history).
