# TASK304 slice 2 (AR-16): one pin for the allow list

The `.claude/settings.json` allow list is pinned once, in `tests/pins/settings-allow.txt` (one rule per line, in order). `tests/check-checkout-current.sh` compares the list to it; `tests/check-memory-rules.sh` (`check_pin`) reads the same file, so the two cannot drift. Changing a rule in settings.json means changing that one file.

Proof: mutants on scratch copies (a rule added to settings; the pin file edited with settings untouched) fail both checks; the head passes both.
