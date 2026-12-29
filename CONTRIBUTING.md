# Contributing

## Setup

Turn on the pre-commit check once per clone. It stops secrets, personal data and unpinned dependencies.

```sh
git config core.hooksPath .githooks
```

## Changes

- Work on a branch, never directly on `main`. Names: `feat/…`, `fix/…`, `docs/…`, `chore/…`.
- Small commits in [Conventional Commits](https://www.conventionalcommits.org) style: `fix: stop motors when the link drops`.
- One purpose per pull request, small enough to review in one sitting. A refactor, a feature and a dependency
  update are three pull requests.
- The pull request says what changes for the user and why, how you tested it, and what you could not test.
- CI must pass. Try firmware changes on the real board.
- Add a line under **Unreleased** in `CHANGELOG.md` for anything a user would notice.
- AI-assisted work is welcome. You are still the author: read the diff and run the checks.

## Dependencies

Pin exact versions. Check the licence *before* adding code, a font, an image, a sound or a web service, and
record it in `THIRD_PARTY.md`.

## Licence of contributions

Only contribute work you have the right to give. By contributing you license your contribution under this
project's [licence](LICENSE), and you also allow the maintainer to release it under other terms, including
commercial ones. You keep the copyright to your work.
