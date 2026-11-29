# Security policy

## Reporting a vulnerability

Report security issues privately using GitHub's **Report a vulnerability** button under the **Security → Advisories** tab of this repository.

Please do not open a public issue for security problems.

Include:

- The firmware version shown in **Settings → System**.
- Steps to reproduce the issue.
- What an attacker could do (the impact).

What to expect:

- A reply confirming the report.
- A fix in the next release, first as a test version when the change is risky.
- Credit in the release notes, if you want it.

## Supported versions

Security fixes go to:

- The latest stable release.
- The latest test version.

See both on the [Releases page](https://davicorrea0.github.io/smalltv-pomodoro/en/releases.html).

## Scope and threat model

This clock is meant for a home network, not the public internet.

- **Plain HTTP:** the web panel, its API, weather lookups and end-of-phase alert (webhook) calls all use plain HTTP. TLS does not fit in this chip's memory.
- **Panel password:** without a password, anyone on the same network can change settings. Set one under **Settings → System**.
- **Signed updates:** network firmware updates are signed with RSA-2048 and verified before the clock switches to the new image.
- **Alexa control:** works without a password by design, because an Echo cannot send one. It only controls the timer (start, pause, stop, switch phase, set the length) and can be turned off in Settings.
