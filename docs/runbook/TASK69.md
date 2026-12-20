# Release packaging ships doc/100_renderpins.md (TASK69)

`.github/workflows/macos.yml` copies each page of `doc/` into `misc/docs/` of the release package. `doc/100_renderpins.md` was the one page the index links that no `cp` line copied. One line now copies it after `090_filelists`, as `100_renderpins.txt`: the user pages (`010` to `085`) are copied as `.txt`, and only `090_filelists` keeps `.md`. The Linux workflows were removed (record 0008), so `macos.yml` is the only release workflow, and no other file lists the pages by name (`git grep '090_filelists'` outside `doc/` finds only the workflow line).

Proofs: `tests/check-workflow-pins.sh`, `tests/check-doc-links.sh`, `tests/check-runbook-index.sh`, `tests/check-runbook-headings.sh`, and `macos.yml` loading with `ruby -ryaml`.
