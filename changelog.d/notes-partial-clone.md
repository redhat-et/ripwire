### Fixed — a field note on a partial clone is not called stale because its old version was never downloaded (#1222, thanks @thebrownhuman)

A stamped field note is compared with the version of its file at the note's commit. On a partial clone, which leaves
old file contents out, that version is usually absent. With git 2.45 or later the absent version read as "the path did not exist then", so a note on an unchanged
symbol in a changed file said `stale="1"`, and the verdict was recorded. With an older git every run scanned the whole promisor
pack, died, and recorded nothing, so the next run paid again: on a partial clone of this repository a warm default map took
2.8 s. ripwire now asks the commit's tree for the old version's name, which needs no download and no scan. The name settles a note
on a file. A note on a symbol in a changed file needs the old text, so on such a clone it is served unmarked until
git downloads the old file, for example by `git show`. On a full clone the one change is a `git config` read when a note is
first checked. Gate: `test/notestalecheck.sh`.
