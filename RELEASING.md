# Releasing

Pushing a signed `vX.Y.Z` tag triggers `.github/workflows/release.yml`,
which verifies that the tag matches `CMakeLists.txt` `PROJECT_VERSION`,
extracts release notes from the matching `## [X.Y.Z]` section of
`CHANGELOG.md`, and publishes the GitHub Release.

## Pre-release competitive quality bar

Right before cutting a new release, benchmark the release candidate against the
strongest real-world C++ weather-API clients and HTTP SDKs. The release target
is **top 2 in every applicable category**, backed by reproducible evidence:

- **Features:** coverage across the supported API families, dynamic variable
  keys, null-to-NaN preservation, retry/token-bucket semantics, and clear error
  handling.
- **Testing:** deterministic offline unit, JSON-parsing, rate-limiter, and
  consumer tests across Linux, macOS, and Windows without redundant bloat.
- **Documentation:** accurate, concise `README.md`, `CONTRIBUTING.md`,
  `CHANGELOG.md`, and runnable examples.
- **Visual aids:** use images, videos, GIFs, SVGs, and Mermaid diagrams
  wherever they clarify architecture, request flows, or workflows as much as
  reasonably possible.
- **Time/space complexity and performance:** measured JSON parsing, memory
  bounds, and request throughput/latency under realistic responses.
- **UI/UX, animations, and visual fidelity** *(where applicable to rendered
  docs or CLI/example output)*: clear hierarchy, scannable layout, and readable
  presentation.
- **User and contributor friendliness:** clear onboarding for both
  non-technical evaluators (supported endpoints, quick start, compiler floors)
  and developers/contributors (`make build`, `make test`, `make lint`, clean
  module boundaries).
- **System design and architecture:** clean core/HTTP/models/API layering,
  private Glaze boundary, and explicit thread-safety contracts.
- **Repository leanness and density:** high delivered value per line relative to
  total standing across the other categories—keep documentation, comments, and
  tests as short as reasonably possible without dropping real clarity or
  coverage.

Before every release, actively look for **new categories** relevant to weather
data SDKs and refresh the list of **competitors and reference examples** so
blind spots do not accumulate across releases.

## Release checklist

1. Run local gates on the release candidate:

   ```sh
   make build
   make test
   make lint
   npx --yes markdownlint-cli2 "**/*.md"
   ```

2. Confirm `CMakeLists.txt` `PROJECT_VERSION` matches `X.Y.Z` and
   `CHANGELOG.md` contains a populated `## [X.Y.Z]` section.
3. Merge the release preparation pull request and confirm CI passes across
   Linux, macOS, and Windows.
4. Create and push a signed `vX.Y.Z` tag:

   ```sh
   git tag -s vX.Y.Z -m "vX.Y.Z"
   git push origin vX.Y.Z
   ```

5. Verify `.github/workflows/release.yml` publishes the GitHub Release with the
   expected notes.
6. Compute the released source tarball `sha256` / `SHA512` and update
   `Formula/open-meteo-cpp.rb`, `ports/open-meteo-cpp/portfile.cmake`, and
   `versions/o-/open-meteo-cpp.json` (`git-tree`) in a follow-up PR.
