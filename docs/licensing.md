# Licensing and distribution

## Project license

The original Streaming Media Source project code and accompanying original
documentation are licensed under the GNU General Public License, version 3
or (at your option) any later version (SPDX: GPL-3.0-or-later). See the accompanying LICENSE file and
[GNU GPLv3 text](https://www.gnu.org/licenses/gpl-3.0.html). Third-party works retain their own copyright and
license terms; the project license does not relicense those works.

This choice allows use, modification and redistribution, including commercial
redistribution, subject to the applicable GPL terms. It does not transfer
copyright ownership.

## Dependency boundary

| Component | Applicable license / status | Distribution boundary |
| --- | --- | --- |
| OBS libobs and frontend API | OBS source terms; checked libobs headers specify GPL-2.0-or-later | Linked to the user's native OBS installation; no OBS binaries copied into our module-only package |
| obs-websocket API header | GPL-2.0-or-later in the pinned header | Used at build time; preserve its upstream notice |
| Qt 6 Core, Gui, Widgets, Network, Svg | Applicable open-source LGPL/GPL terms; GPLv3 path available | Uses compatible OBS Qt libraries; no Qt binaries copied into our module-only package |
| Shared starter runtime headers | GPL-2.0-or-later, explicit file SPDX identifiers | Embedded in plugin; original license identifiers and exact provenance in `src/runtime/origin.json` |
| Mingcute-derived dock icons | Apache-2.0 | Embedded SVGs; retain upstream license and attribution, document modifications and verify each asset's origin |
| yt-dlp source | Unlicense | Separate upstream process |
| Standalone PyInstaller yt-dlp | GPLv3+ plus component-specific notices | Separate upstream process; no redistribution in public module-only package |
| Deno | MIT plus transitive dependency licenses | Separate upstream process; no redistribution in public module-only package |

References:

- [OBS source and license](https://github.com/obsproject/obs-studio/tree/32.2.0)
- [Pinned WebSocket API header](https://github.com/obsproject/obs-websocket/blob/1ef34bf48110c2a18184e50e41cd0b1a855e2147/lib/obs-websocket-api.h)
- [Qt licensing](https://doc.qt.io/qt-6/licensing.html)
- [yt-dlp license and standalone binary terms](https://github.com/yt-dlp/yt-dlp/tree/2026.11.23#license)
- [Deno MIT license](https://github.com/denoland/deno/blob/v2.9.9/LICENSE.md)
- [GNU GPLv3](https://www.gnu.org/licenses/gpl-3.0.html), including sections 4–6 on source and object-code distribution.

See [third-party runtime notices](https://github.com/myrqyry/streaming-media-source/tree/master/third-party) for pinned
runtime versions and notices. Confirm the actual SDK and dependency
licenses for every new platform and build configuration.

## Preferred public release model

Publish the plugin module, project license and notices together with
equivalent no-extra-charge access to the exact corresponding source and
build/install scripts for that artifact. Record its source revision,
OBS SDK version, Qt version, toolchain, pinned dependencies and SHA-256.
Provide any required corresponding source for the covered combined work
under GPLv3 section 6; do not assume every dynamically linked library is
automatically a System Library. Do not rely solely on a moving branch or
an upstream homepage. Keep the source offer usable for as long as required.

For the initial module-only distribution, the user explicitly downloads
official upstream executables using the dock links and places them in a
private writable runtime directory. See the
[runtime setup guide](https://github.com/myrqyry/streaming-media-source/blob/master/docs/runtime-setup.md).
The user verifies the downloaded files against published checksums. No
system PATH changes are required. Initial manual setup does not download or
redistribute these files on the user's behalf.

Automatic first-run provisioning remains optional future work. The
explicit opt-in managed updater downloads the extractor directly from
the official upstream release for complete bundled or manual pairs on
Linux x86_64, Windows x64 and macOS Intel/Apple Silicon. It does not host
or redistribute upstream binaries, replace Deno, or modify system tools.
Linux update execution is qualified; Windows/macOS updater execution
remains unqualified. The existing
bundled archive is a local development/testing artifact, not a cleared
public distribution. If we later host bundled third-party executables,
first satisfy their exact corresponding-source and dependency-notice
obligations, including those of the PyInstaller build and Deno dependencies.

## Review of the December 11, 2026 Linux candidate

The installed Linux candidate uses the existing GPL-3.0-or-later project
license. No license change is needed for the currently identified
dependencies. The two embedded shared runtime headers match the recorded
committed upstream blobs byte-for-byte and retain GPL-2.0-or-later SPDX
identifiers; they may be combined under GPLv3. The installed module links
libobs, obs-frontend-api and Qt 6 Core/Gui/Widgets/Network/Svg. The pinned
obs-websocket API header matches the recorded SHA-256. The actual local Qt
packages are 6.4.2; record the exact SDK/toolchain per public CI artifact.

The following notice files were compared byte-for-byte with the specified
upstream revisions, and all matched:

| Included file | Upstream revision |
| --- | --- |
| `MINGCUTE-LICENSE.txt` | [ca98bb5](https://github.com/mingcute-design/mingcute-icons/blob/ca98bb55513a22ff0dab713aaf7870b512944653/LICENSE) |
| `third-party/yt-dlp-LICENSE.txt` | [2026.11.23](https://github.com/yt-dlp/yt-dlp/blob/2026.11.23/LICENSE) |
| `third-party/yt-dlp-THIRD_PARTY_LICENSES.txt` | [2026.11.23](https://github.com/yt-dlp/yt-dlp/blob/2026.11.23/THIRD_PARTY_LICENSES.txt) |
| `third-party/deno-LICENSE.md` | [v2.9.9](https://github.com/denoland/deno/blob/v2.9.9/LICENSE.md) |

These checks establish the identity of the notices, not complete
redistribution compliance. In particular:

- **Module-only:** retain the existing license and notice payload. Before
  publication, document the exact corresponding-source offer for the
  artifact, including required linked OBS/Qt code and interface/build
  inputs, with the precise SDK, dependency revisions and patches. GPLv3
  section 6(d) permits equivalent access on another server with clear
  directions next to the binary, but responsibility for continued
  availability remains with the distributor. A plugin-only archive or
  moving upstream link alone is not proof of compliance.
- **Bundled yt-dlp:** the upstream standalone executable contains GPLv3+
  code. The included notices are correct; the exact bundled dependency
  sources and build inputs still need a maintained corresponding-source
  delivery plan, not merely the yt-dlp source tag or an upstream contact.
- **Bundled Deno:** the verified Linux ZIP contains only the executable.
  The top-level MIT text is correct, but the dependency inventory and
  required third-party copyright/license notices for that binary have
  not been established. Do not treat this bundle as cleared.
- **Embedded SVGs:** the Apache license text matches upstream, and the
  updated notice identifies the pin, Colorway intermediate revision,
  exact upstream path and SHA-256 for each of the 11 embedded icons.
  All 11 match upstream optimized package SVGs after outer whitespace
  removal. Runtime tinting/scaling is documented; the complete pinned
  upstream tree contains no separate NOTICE file. This closes the
  identified icon provenance gap for these assets.

### Corresponding-source delivery plan

For each future module-only hosted release, retain and link the exact
verified project source archive from the same CI run as the binaries.
Also provide the exact shared CI build scripts and any SDK modifications.
The current shared CI revision is
[d03a43a](https://github.com/myrqyry/obs-plugin-ci/tree/d03a43aa4a574b2ddd35f0e57e7946f7794780c9).
Its `scripts/obs-sdk-pins.json` and `scripts/native_sdk.py` identify the
OBS source archives, dependency release pins and platform patches.

| CI SDK target | OBS source archive | SHA-256 | OBS dependency release |
| --- | --- | --- | --- |
| 32.2.0 | [tag archive](https://github.com/obsproject/obs-studio/archive/refs/tags/32.2.0.tar.gz) | `c333e4a7d5c4a94c7bb4833f046368e0ac5e981fb3964ca4981b23be1dfbda4a` | 2026-07-15 |
| 33.0.3 | [tag archive](https://github.com/obsproject/obs-studio/archive/refs/tags/33.0.3.tar.gz) | `b0eff217a972e1dd9951ce24d66595c723dde847461b16de07eb33d75ec34659` | 2026-10-23 |

Both OBS archives were retrieved and SHA-256 verified against the shared
CI pin. The dependency recipe archives were retrieved by immutable commit
(`8683107a02300923abe4f293920f4b5edc8cb624` for July 15 and
`cbf0a3d8a0a34c07e822bda22a5f8214f91801d7` for October 23).
All Qt recipe/checksum/patch files were matched to their Git tree blobs.
Both Windows and macOS recipes specify Qt 6.11.1; the October macOS recipe
adds QTBUG-147602 to the July patch set. Qt Base and Qt SVG source archives
in both the ZIP and tar.xz formats were retrieved and verified against
the exact hashes in both recipe revisions. The archive URLs, checksums,
patch lists and sizes are recorded in
`third-party/hosted-source-pins.json`. Source bytes are retained locally
for release preparation, not hosted as a public offer yet.

The Linux hosted recipes use distribution-provided Qt packages on Ubuntu
24.04 for OBS 32 and Ubuntu 26.04 for OBS 33. The successful
[hosted run 48935652892](https://github.com/myrqyry/streaming-media-source/actions/runs/48935652892)
at `043167885e022a1cef9b45adc911cbf0c439adeb` provides actual Linux
package versions in its installation logs:

| Hosted target | Qt Base source package | Qt SVG source package |
| --- | --- | --- |
| Ubuntu 24.04 / OBS 32.2.0 | `qt6-base 6.4.2+dfsg-21.1build5` | `qt6-svg 6.4.2-4ubuntu3` |
| Ubuntu 26.04 / OBS 33.0.3 | `qt6-base 6.10.2+dfsg-7` | `qt6-svg 6.10.2-2` |

All four exact source packages, including their .dsc, upstream tarballs
and Debian packaging/patch tarballs, have been retrieved from the
Launchpad publication records. Each member was checked against the
retrieved .dsc SHA-256 and size. Independent verification of the .dsc
signatures was not performed. URLs, hashes and observed artifact
identities are retained in `third-party/hosted-artifact-review.json`.
All eight hosted native jobs passed (17 tests per Linux target and
16 per Windows/macOS target). All eight module-only archives and the
99-file exact Git source export were downloaded and checksum-verified;
the binaries contain the four expected notices, with Windows CRLF
conversion only, and no bundled runtime executables. This review is
not proof of complete transitive corresponding source or native
cross-platform playback.

### Direct-linkage review for the eight hosted artifacts

Static ELF, PE and Mach-O import inspection of the actual downloaded
modules confirms that each directly requires libobs, obs-frontend-api,
Qt Core, Gui, Widgets, Network and Svg. The remaining direct imports
are operating-system libraries/frameworks and compiler/C/C++ runtimes.
The source code's CMake link declarations agree with that inventory.
Both pinned WebSocket interface headers were independently retrieved
and checksum-verified. Per-module hashes and import lists are recorded
in `third-party/hosted-linkage-review.json`.

For the module-only release, prioritize the exact project and OBS/Qt
source materials and build/install inputs already collected. Review the
remaining host dependency scope under GPLv3 section 1, including its
System Library definition; not every dynamically linked dependency is
automatically excluded. The plugin packages do not convey OBS, Qt,
OS libraries, FFmpeg, Deno or yt-dlp as separate binaries. The direct
import inventory is not a complete transitive or runtime-loaded library
graph and cannot certify every embedded build input. Preserve any
additional corresponding source required by the actual covered work.
A portable local source-review archive containing the exact project,
shared build scripts, verified upstream OBS/Qt materials, Linux source
packages/patches, interface headers and review receipts was assembled
and all included files verified. It has not been published as a source
offer. A public release still needs the maintained source-access
arrangement and remaining scope review; do not use this archive as a
claim of formal clearance.

Do not substitute Windows/macOS Qt sources for the actual Linux
source package versions.
The Qt recipes also build additional modules; these two module archives
are not a complete inventory of transitive linked dependency source.
The declared Windows/macOS Qt pins describe the build recipes; the
successful hosted run and downloaded package receipts establish build
qualification, not an independently exhaustive dependency inventory. Archive or maintain equivalent access to the
actual covered OBS and Qt sources (including relevant patches and
interface headers), not merely the dependency binary release. For
Linux distribution packages, record exact source package names and
versions and include the packaging patches/build inputs; for Windows
and macOS, identify the actual Qt and OBS dependency source revisions
used by the pinned dependencies. Record source and object-code hashes
and keep the source links with every artifact. Verify retrieval and
required build/install inputs before authorizing a release draft.
The existing release audit verifies the project source payload; it
does not independently establish complete corresponding source for all
linked dependencies.

Local development evidence is separate: the installed candidate's OBS
runtime is the Ubuntu/PPA package `32.2.0-0obsproject1~noble`, but the
selected local libobs CMake package reports `32.0.1` and links the
distribution's newer shared library. Local Qt source package versions
are `qt6-base 6.4.2+dfsg-21.1build5` and
`qt6-svg 6.4.2-4ubuntu3`. The exact local SDK header provenance is not
fully established. Do not present the local binary as an exact pinned
OBS 32.2.0 SDK build for public distribution. A verified local project
source archive (the actual build commit) and pinned CI source archive
have been preserved with artifact checksums; these are not yet a
complete corresponding-source offer.

Recommended initial release: module-only, with exact corresponding
source and dependency provenance, and user-initiated upstream runtime
downloads. Keep the bundled archive local until its extra obligations
are satisfied. Commercial redistribution is permitted by the GPL subject
to compliance; do not impose additional restrictions on recipients.
Software licensing does not itself authorize use or redistribution of
third-party video/audio content, or resolve provider terms of service.
No public release is authorized by this technical review.

## Source provenance

The project contains its own native C++/Qt implementation, tests and
build scripts, together with the separately identified third-party
license texts. Linux SDK preparation was adapted from the project's
Framerot-family work, as recorded in the script and CI guide. Confirm
rights to any externally copied material and retain any applicable
upstream copyright or attribution notices before releasing. Do not
assume a public repository alone establishes a license or clears every
redistribution obligation.

This is a technical release policy, not a formal legal opinion.
