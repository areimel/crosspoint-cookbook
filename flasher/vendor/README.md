# Vendored ESP Web Tools

These files are the published `dist/web/` bundle of **esp-web-tools**, committed here so the
local flasher (`flasher/index.html`) loads its firmware-writing JS from this repo instead of
a third-party CDN. This removes the supply-chain trust on a CDN at flash time and lets the
flasher run fully offline.

- **Package:** `esp-web-tools`
- **Version:** `10.2.1`
- **Vendored:** 2026-06-13
- **Source:** `npm pack esp-web-tools@10` → extract `package/dist/web/*` into this directory.

## Updating

```sh
tmp=$(mktemp -d) && cd "$tmp" && npm pack esp-web-tools@10 && tar -xzf esp-web-tools-*.tgz
cp package/dist/web/* <repo>/flasher/vendor/
```

Then bump the version + date above. The entry point is `install-button.js`; the other files
are the chunks it imports at runtime (one per supported chip plus shared UI/styles), so copy
the whole directory.
