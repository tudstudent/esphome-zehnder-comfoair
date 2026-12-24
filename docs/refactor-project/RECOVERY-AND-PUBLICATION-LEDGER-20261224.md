# Recovery And Publication Ledger (NEW, 2026-12-24, public candidate r3)

This is a NEW coordination and publication status ledger. It is not a recovered
historical record, not original Git history and not product acceptance. Product
work remains PAUSED.

## Backup Status

- Backup prepared locally; no push yet. Publication authorization and actual
  safety checks are coordinator-owned.
- Public candidate refs are NEW orphan backup roots:
  - `recovery/20261224/P1`, `recovery/20261224/P2`, `recovery/20261224/P3`,
    `recovery/20261224/P5`, `recovery/20261224/P6` and
    `recovery/20261224/P7`: the same six NEW orphan backup commits and exact
    verified source trees prepared in candidate r2, reused unchanged. They have
    no original ancestry and are not product acceptance.
  - `recovery/20261224/control`: this separate NEW orphan ledger-only root
    commit, containing only this publication-safe ledger.
- Exact P4 is withheld and absent from this public candidate: no P4 ref, commit,
  tree, objects or history are present. P4 source and private evidence stay
  local and unchanged; the latest P4 repair remains not rechecked, not accepted
  and not committed. P4 publication is not authorized.

## Git Ancestry And Phase Limits

- Full original Git ancestry is incomplete. No public candidate commit has
  original ancestry or claims full original history. P1-P3 NEW snapshot trees
  match recorded accepted tree identities for content, paths and modes only;
  their NEW commit IDs are distinct.
- P4: exact baseline and repaired tree content was recovered and verified
  separately, but the original P4 commit object is missing. This is a declared
  gap; no original P4 commit is claimed, and P4 remains not accepted.
- P5: separate lineage recovery recovered and verified the exact original P5
  two-commit range (base plus two commits, with their trees and deltas) and
  preserved it locally; no P5 replay has started. The public P5 snapshot is a
  separate NEW orphan backup of observed working-tree state and is unrelated
  backup history: it is not the recovered original P5 commits or range, has no
  original ancestry and is not acceptance.
- P6 and P7 are NEW orphan backups of observed unaccepted working-tree state;
  no retained original tree or manifest identity and no acceptance is claimed.
  P4 working-tree changes are not merged into accepted history.

## Next Step And Stop

- If product work is separately authorized to resume, the next product step is
  recheck of the existing P4 fixture fix. The bounded continuation stops after
  a P5-only rebase; no further product work, acceptance or release is claimed
  or authorized by this backup.
- Publication destination is the owner's personal public GitHub fork only; the
  original maintainer repository is not a destination and remains untouched.
  No upstream push or pull request is authorized. Publication authorization
  and actual safety checks are coordinator-owned.
