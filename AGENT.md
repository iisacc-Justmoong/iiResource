# iiResource agent guidance

- Use iiSDKCore Contracts as the shared foundation; keep this SDK independent of other SDKs, UI, filesystem and network implementations.
- Public headers and their sources live together under `src/iiResource/`.
- Resource, revision, location and replica identities are distinct; never derive identity from a hash or locator.
- Preserve unknown and unverified states. Do not turn a declared replica into proof of availability or integrity.
- Change tests and paired human/agent documentation alongside source changes. Use `build/` for builds and test artifacts.
- `docs/ResourceModel.md` is authoritative and `docs/ResourceModel.agent.json` is its structured projection.
