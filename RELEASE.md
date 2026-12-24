# Releasing Firmware

GitHub Actions is set up to automatically build and release firmware.

It will automatically build firmware when one of the following tag formats are pushed.

- `companion-v1.0.0`
- `repeater-v1.0.0`
- `room-server-v1.0.0`

> NOTE: replace `v1.0.0` with the version you want to release as.

- You can push one, or more tags on the same commit, and they will all build separately.
- Once the firmware has been built, a new (draft) GitHub Release will be created.
- You will need to update the release notes, and publish it.

## Cardputer Zero integration and release workflow

- Use `cardputer-zero` as the integration and release branch. Start each
  independent feature or fix from its current tip in a focused `feature/*` or
  `fix/*` branch. Keep unrelated local work untouched when switching branches.
- Run the relevant tests and complete the agreed Cardputer Zero check before
  merging a reviewed feature branch into `cardputer-zero`.
- Create release tags only on the approved, versioned commit already merged to
  `cardputer-zero`. Build the stripped ARM64 `.deb` from that tag and verify
  that its package manifest names the same commit.
- Update the README overview and “What's new” section, `app-builder.json`
  Store summary and description, GUI changelog, and GitHub release notes
  together. Check the README and Store copy against the published listing, and
  add a GitHub download link only after verifying that the exact source tag,
  release, and asset exist on GitHub.
