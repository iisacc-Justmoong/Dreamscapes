# Native editor and workspace view models

> 현재 게시 계약: 외부 SNS 및 Buffer 연결·전송은 네이티브 앱의 활성 경로에서 제거되었다. 이 문서의 이전 소셜·Buffer 절과 그 검증 수치는 당시 기록이며 현재 기능이 아니다. 현행 동작은 [플랫폼 내보내기와 Society 게시 초안](#플랫폼-내보내기와-society-게시-초안)을 따른다.

## Launch license session

현재 앱은 라이선스 검사를 항상 시작하며 첫 판정 전에는 열람 전용이다. Society의
SOC-4 서명 판정과 계정의 30일 체험 이력을 결합하고 활성 세션의 후속 판정도 반영한다.
유효한 체험이나 유료 권한은 쓰기를 허용하며, 체험 종료·연간 결제 기한·폐기 또는
재검증 유예 만료는 열람 전용으로 되돌린다. 성공적인 갱신은 다시 쓰기를 허용한다.
확인은 캔버스나 `.iisc`에 허가를 저장하지 않으며 Account 설정은 결과를 표시한다.

체험 종료 시각은 계정·제품·메이저 버전별로 서버에 유지하며 종전 로컬 기록을 더 이른
만료와 종료 방향으로 병합한다. 새 기기의 최초 오프라인 실행은 계정 증명이 없어 열람
전용이다. 늦게 이관된 과거 기록은 다른 오프라인 기기에 기존 서명 증명이 만료되거나
재검증될 때 반영된다. iOS·Android 중개 경로와 Windows Store PFN은 아직 미완료이며
현재 앱 0.3.3은 1.x 유료 권한의 대상이 아니다. 전체 차단 모드는
호환성 검사용 명시적 선택지로 남아 있다.

## Editor actions

Timeline playback projects the current document's unmuted audio tracks to a
native float PCM output while the visual playhead advances. Audio is mixed in
bounded blocks from the immutable document snapshot, with clip timing, source
offsets, track/clip gain and mono/stereo sample rates respected. The audio
worker starts at the current visual playback time and is canceled on pause,
seek, document switch or editor exit. A missing output device reports a
timeline message without changing the document or preventing visual playback.
The output device's buffering latency is not measured, so this is clock-based
preview synchronization rather than sample-accurate device-clock sync. Audio
edits made during playback take effect on the next play from a fresh snapshot.

The Brush tool connects its LVUI panel and pointer input to iiSharedCanvas
bitmap editing. Color, size, hardness, opacity and flow affect the brush;
pointer pressure and tilt are passed to the paint engine. A gesture
uses a captured document revision and a newly allocated raster asset for the
selected bitmap layer. Static layers retain one source; a dynamic layer writes
an exact-frame source key based on the frame's held image. Other layers, earlier
frames, existing assets and files remain unchanged. The in-progress gesture is
private to the editor; cancel, an invalid input or a changed document, selection
or frame must discard it. Stroke processing and composited preview run away
from the view thread, and only a completed, still-current stroke may commit.
The source file changes only when the user saves the document. Other brush
presets and advanced controls are not yet connected.

The Light adjustment panel uses iiGraphicAdjust's rendered-sRGB light controls:
exposure from -5 to 5 stops and contrast, highlights, shadows, whites and
blacks from -100 to 100. Its target is the selected static bitmap layer. A
preview is prepared from an immutable document snapshot on a worker and never
edits the document; Apply commits only that preview to the same selected layer
and frame if the document revision is still current. The changed raster gets a
new asset identity, preserving the original and any other layer sharing it.
Selection, frame, viewport or document changes invalidate pending work. Auto
analyzes the selected bitmap on the worker and fills an uncommitted slider draft;
it does not apply or save that draft. Transparent-only images and unavailable
workers report an error. The controls support static bitmap layers; other
adjustment categories and unsupported layer types remain unavailable.

The Home sidebar's Tools action opens the same live editor workspace and
document session as the Editor route. It does not mount a static tool catalog
or replace an already open canvas.

The File, Layers, Elements, Background Mask, Color and Replace panel paths
exposed through the native `--view` command open their corresponding panel
inside that same editor session. They do not create a disconnected empty
document. Color and Replace require their worker-backed provider; if it is
unavailable the route reports that condition. Other migrated component paths
can still resolve to their simplified placeholder views.

The Layers panel's Delete action removes the selected layer and its keyframes
from the in-memory draft, preserves all assets and immutable rendering snapshots,
and selects the closest remaining layer. It does not modify the source file until
the user saves. Invalid selection and reentrant document changes must not corrupt
the active document.

Timeline clips for static and keyframed bitmap/vector layers support transient
move and trim previews. Trimming changes the visible range without deleting
source or motion keys. Moving translates subsequent source keys and all motion
keys with the clip while retaining iiSharedCanvas's required frame-zero source
owner. It clamps the move so even hidden keys remain within the document timeline. A
release commits a single document edit; cancellation or a changed document
leaves the source untouched. Audio and video clip editing have separate timing
semantics and are not provided by this operation.

The Layers panel's new-layer menu creates a selected empty static or dynamic
bitmap or vector layer in the current document. Infinite-canvas bitmap sources
use sparse chunks. The installed iiSharedCanvas requires finite-canvas bitmaps
to have actual pixels, so those start transparent at the canvas extent and are
limited to 16 megapixels for interactive allocation. Vectors retain the
document extent, and dynamic sources include their required frame-zero key.
Creation is an in-memory edit until the existing save action commits it.
Existing assets and renderer snapshots remain unchanged.

The Elements tool projects the selected static vector layer's actual path
geometry. Quadratic and cubic extrema determine the local bounds; stroke
expansion is excluded. Width and height reflect the layer's transform and are
committed with Enter. Resizing changes the selected layer transform around its
existing local origin, preserving the source asset and other layers. The
proportions toggle is session state. Uncommitted input is discarded when the
selection or document changes. A hidden panel does not recalculate bounds.
Layer selection is associated with the document generation so that replacing
an open document cannot temporarily expose a same-named old selection to the
Elements or Layers inspector.
Empty or degenerate paths, singular transforms, bitmap and motion-bearing
layers are unavailable. A vector path does not imply a stored rectangle,
ellipse or polygon type, so shape-specific parameters for existing artwork
remain unavailable. Shape creation and transform handles are described below.

The Figma Elements Fill field reads the selected static vector asset's actual
solid colors. A common color is displayed as hexadecimal; differing colors
are shown as mixed, and paths without a fill cannot be edited by this field.
Submitting an RGB value preserves each path's existing alpha; an explicit
RGBA value changes alpha too. An invalid input or a changed selection cannot
edit the document. A shared vector asset is copied before changing its fill,
so other layers and mask references keep their original content. An exclusively
referenced asset is edited in place unless an immutable document snapshot is
still borrowed; repeating the same color does not change the revision. The
change marks the document dirty and updates the rendered frame. A color-picker popup
and gradient or image fills are not yet connected.

The Background Color view uses iiColorManager for its nine picker modes and
color-space conversions. Picker edits are a session draft. Applying a solid,
linear or radial multi-stop fill prepares a new finite-canvas background on a
worker, and commits it only if the same document revision is still current.
The background is the `canvas.background.layer` layer, never the selected
artwork layer. Existing background layer properties and other shared assets
are preserved. Opening a different document, an intervening edit, invalid
colors, unsupported artboards or an infinite canvas cannot commit a stale or
partial background. The original file changes only through Save.
The picker provides its current mode's channel controls as well as RGB, HSB,
Lab and generic CMYK fields; alpha and opacity are separate multipliers.
Gradient stops, angle, interpolation, catalog swatches and presets are draft
settings. Recent colors are kept only for this app session after an apply.
An intervening document edit cancels worker-side pixel generation where
possible. The panel labels these inputs as a new fill: an existing raster
background has no stored editable gradient parameters, so the view does not
pretend its initial draft reproduces those parameters.

Background Replace accepts a locally selected image or IISC file as a new
background asset in the current IISC draft. An IISC source is rendered at its
first frame; its layers and metadata are never copied into or edited by the
destination. Fill, Fit and Stretch describe the resulting image's placement on
the finite canvas. Decoding, source rendering and document preparation run on
a worker and commit only against the captured destination revision. Cancelled
file selection, a source that changes while being read, an intervening edit,
an over-limit source and an unsupported canvas cannot partially change the
document. Neither source nor destination file is written by Replace; the
destination file changes only on Save. Generative replacement, subject
matching and lighting remain unavailable until their providers are connected.

The Background tool's Mask view manages the selected artwork layer's IISC
mask stack. A new raster identity mask contains one white pixel and white
outside coverage, so adding it initially leaves the rendered layer unchanged
without allocating a full-canvas bitmap. Users can select, duplicate, delete,
enable, invert and combine stack entries and adjust their density and feather;
the stack can also be bypassed. A duplicate owns a separate asset. Removing
an entry preserves its asset because it may still be referenced elsewhere.
Mask edits update the document only when explicitly invoked; row selection is
session state, and retired rows cannot act on a replacement document. The
iiSharedCanvas editor upgrades older in-memory format metadata when an
appearance operation requires it. Existing legacy raster, vector and filter
masks are preserved and reported but are not editable in this panel. Lasso
selection can add vector masks as described below. Painting into the identity
mask and the ML Remove Background view remain unconnected.

The layer Histogram view reads the actual displayed composite preview and
computes RGB channel distributions and encoded-RGB luma statistics on a worker. The
readout is labeled as preview-sampled: it is not a claim about full-resolution
pixels. Fully transparent pixels are excluded; other pixels each contribute one
sample regardless of alpha. RGB, red, green and blue are
session-only display choices. Requests coalesce to the newest rendered frame,
and hiding the view or changing documents retires old results without editing
the canvas or blocking playback on the view thread.

The Audio Track panel selects actual IISC audio tracks by stable track ID.
Creating a track, changing its mute or gain, and importing an audio clip are
document edits; changing the selected track is session state. PCM16 WAV input
is read and decoded on a worker from the explicitly selected local file. Its
source sample rate, channels and samples are preserved without implicit
resampling. Import places the entire clip at the current playhead and extends
the document timeline if necessary. Since IISC clip durations use whole
timeline frames, the source is padded with at most one frame of silence to
retain a sub-frame tail. An overlapping clip, changed source file,
invalid audio, a changed document revision or an unavailable file picker is
reported without partially changing the canvas. The imported sound remains in
the unsaved document until Save. Timeline playback resamples its unmuted clips
to the output format. Fades, pan, ducking and sync analysis remain separate
capabilities and are not provided by this panel.

The Trim segment chooses an existing clip on the selected audio track. Its
range is entered in timeline seconds and is rounded to the nearest timeline
frame. Applying a valid subrange adjusts the clip's start, duration, and source
sample offset without modifying the audio asset. Sample offsets are rounded
down to the nearest source sample; the fractional difference is less than one
sample. The operation cannot expand a clip, cross a neighboring clip, or commit
after the source document changes. The selected track and clip and an uncommitted
range remain view state. Waveform display and fades are not yet connected.

The Elements shape choices select a session-only drawing tool. A drag is mapped
from the displayed, aspect-fitted canvas preview to document coordinates and
shows a temporary outline. Only release creates a new static vector layer;
canceling the gesture, changing the document or leaving the tool creates no
layer. Rectangle, ellipse, polygon and line/arrow use the existing Elements
catalog's initial shape, solid fill, stroke color and width, rectangle radius,
polygon sides and star setting, and line end arrow. The vector renderer applies
a centered stroke; the former inside/outside and cap options are not yet
represented. The created vector is selected and can be resized and recolored by
the existing inspector and transformed using the selection handles. Editing
shape-specific parameters on an existing vector remains separate work.

## Society storage provider contract

Local PNG, JPEG, BMP, WebP, TIFF and TGA files selected through Home,
Files or the native Open dialog are decoded with iiVisualCodec on the file
worker into an unsaved iiSharedCanvas bitmap canvas. The codec applies its
orientation and working-color conversion. The still layer spans one second at the document's
default frame rate. Opening an image never changes or associates the source as
an `.iisc` working file: Save requires a new `.iisc` path, and the source is
checked for replacement while decoding. Animated or layered formats are not
advertised as flattened image imports. Existing unsaved canvases remain
protected and stale asynchronous completions cannot replace a newer document.

Image import depends on the JPEG ABI used when the installed iiVisualCodec
archive was built. The codec package must select a matching libjpeg; linking
ABI 80 to a codec built with ABI 62 fails at runtime even if the app links.
The file-model contract exercises JPEG and the other advertised image formats.
Older installed codec packages may not advertise their JPEG ABI and require
the matching JPEG headers and library to be selected at configuration time.

On desktop, Dreamscapes uses the Society daemon's same-user broker for Files,
Assets, Generation History and Models. `SOCIETY_LOCAL_BROKER_DIR` can select a
broker. `SOCIETY_CONTAINER_PATH` can constrain the drive that broker announces.
The daemon supplies revision-pinned directory pages and prepares selected files.
Dreamscapes validates the selected manifest and the returned path before
opening a file. Ordinary browsing reads one folder. Recursive searches have
depth and entry bounds. The broker budget is 20 seconds for a listing and five
minutes to prepare a file. An unavailable daemon or a drive change is surfaced
as an error. Only the newest worker request publishes its view model snapshot.
Mobile reads through its on-device storage provider.

The Generation History route maintains a review session separate from the
current in-memory generation session. A worker reads the selected history
directory from the storage provider. The initial order follows modification
time and later arrivals append to preserve review positions. Remote entries
carry a logical reference. Resident files supply their real paths and image
previews use the asynchronous native image loader.
Videos without a known preview remain without an image. Selecting, filtering,
or reviewing an item only changes the history session, never its source file.
When one supported still image is focused or selected, the review gallery's
Edit action prepares its referenced file through Society and imports it into
an unsaved editor canvas.
Unsupported files, video and multi-selection do not expose this action until
the corresponding editor import is available; no subset is silently edited.
An unsaved editor document is not replaced, and failed imports remain visible
in the review status.
The review context menu can save one locally available original to a new file.
The native picker captures the menu's original target before focus can change;
canceling it changes nothing. The file worker captures a stable source snapshot
and exclusively publishes it at the chosen path without transcoding or
overwriting another file. The destination must retain the original extension.
Unavailable sources, stale revisions, an already existing destination and
worker failures are reported in the review status. Remote-only results and
batch export are not presented as supported by this single-file action.
An unavailable or changing container reports an error instead of an empty
successful history. Refreshes preserve session selection for surviving file
identities, and stale or post-close worker completions are ignored. The current
storage request is limited to 10,000 entries and reports an error if exceeded.
The desktop provider reads those entries in revision-checked daemon pages.

The review workspace compares two to four selected still-image results in a
retained overlay, leaving the gallery's selection, focus and scroll state in
place. Pan, zoom, fit and 100% operate on supplied preview pixels only; the
view never changes the originals. Synchronized comparison uses one pixel scale
and shared relative center, while unsynchronized panes can be adjusted
independently. An unavailable preview is reported per pane, and late image
results from a closed or replaced comparison are ignored.
Home's recent-files projection reads the selected Society Files catalogue on a
worker, including nested files, and shows up to twenty recently modified
resident entries. Returning Home refreshes the catalogue. The displayed date
comes from the modification timestamp carried by the storage provider.
The selected-file panel follows the actual selected entry and uses the native
preview provider when supported. Locally available `.iisc` files and supported
still images open through the asynchronous canvas file service; other file types remain
non-openable until a matching editor import service is connected. An unavailable
store is distinguishable from an available, empty store.
If a selection notification causes another Home refresh or selection, the
selected-file projection reconciles to the latest requested file after the
current notification completes.
Home requests only the newest twenty history records on startup and displays
their actual names and available previews. Opening a recent record goes to
history with that record focused; reviewing a selection goes to history with
those records selected. The full history is requested only when its view is
opened. An empty available store and an unavailable store have distinct states.

## Layer inspector contract

The Layers view projects the selected iiSharedCanvas layer, including its real
kind, opacity and blend mode. Selection and an incomplete text edit are view
state: they cannot change the document. A valid opacity commit, slider move or
blend selection edits only the selected layer through DocumentEditor, marks the
document dirty, invalidates the frame renderer, and can be saved through the
existing canvas file model. Invalid percentages, unsupported blend modes and
commands without a selection leave the document untouched. Selecting another
layer discards an uncommitted opacity draft and displays that layer's values.
The opacity control and blend list use LVUI widgets and the panel's Figma
reference; example layers in that reference are never used as document data.
Selection notifications may cause a new selection; the layer list reconciles
to the final selection without modifying the canvas or retaining stale rows.
The Information segment reads the selected layer's actual current-frame asset,
dimensions and representation. Unknown color profile, bit depth or origin is
shown as unavailable; seeking to a frame with another source updates the
display without modifying the document.

## Timeline projection contract

The timeline's Figma `new-layer` action opens the LVUI creation menu. A user
may explicitly add a static or dynamic bitmap or vector layer, or an empty
audio track, to the current document; opening the menu and navigating the view
never add tracks. An audio track is appended after visual layers and existing
audio tracks, receives a unique document identity and a default name, and is
saved in the same `.iisc`. Creation marks the file dirty and refreshes the
timeline without invalidating an unchanged visual frame. A snapshot held by a
worker remains unchanged. The timeline plays audio clips with the visual
playhead and allows moving or trimming a clip on its existing track. The Audio
Track panel provides import, trim, mute and gain editing.

The timeline projects real visual layers, source and motion keyframes within
its visible bounds from the attached iiSharedCanvas document. Layer frame ranges
are inclusive in the document and half-open in the renderer. An absent range
spans the document duration. Scrubbing changes the playhead without changing the
document revision or unsaved state; the preceding rendered frame stays visible
until the next frame arrives. Bitmap and vector layers, including dynamic and
animated layers, can be moved or trimmed under the key-preservation rules above.
Dragging shows a temporary range and translated key markers; cancel discards it,
and release commits through iiSharedCanvas. A document or selection change
during the gesture cancels it. Visible source and motion keys can likewise be
dragged inside their layer's visible range: preview is transient, release moves
only that key, and a conflicting destination is rejected. Source frame zero is
the required ownership anchor and cannot be moved. Real audio tracks and clip
ranges are projected after visual layers, including empty authored tracks.
Audio dragging displays a transient preview, is bounded by the adjacent clips
and timeline, and queues a document edit only on release. Trimming cannot
extend the source; its start adjusts the source sample offset. The worker
preserves the immutable snapshot and rejects an edit if the document changes
before it commits. The same controls work when the Audio Track panel is hidden.
Time-based tick rendering and direct video clip editing are not yet connected.

## Canvas size contract

The native Canvas tool displays the open document's real pixel extent. Width
and height are drafts until submitted; accepting them resizes a finite root
canvas around its center without modifying source pixels. Layer motion follows
the shifted base transform, and unlinked masks shift in canvas space while
linked masks remain layer-local. The first operation supports finite documents
without artboards or Dissolve blending; unsupported canvas
structures are rejected without changing the document. The current native
document does not expose persistent print resolution or resampling here, so
those controls must not pretend to save either property. A resize commits one
visual document revision and uses the existing file-save path.

The Mirror segment reflects layer transforms horizontally or vertically within
the finite canvas and applies the same reflection to unlinked masks; linked
masks and motion stay in their local coordinates. It retains the source pixels.
The view-only mirror and text-preservation options remain unavailable until
their respective native view and text semantics are connected.

The Rotate segment applies quarter-turn presets plus a bounded custom angle to
the actual finite canvas, expands its bounds, and transforms layers and unlinked
masks without rewriting pixel assets. The layer-preserving mode is required;
artboards and Dissolve remain unavailable under the same constraints as resize.

## Publishing review settings

> 이 절의 초기 영문 설명은 과거 구현 기록이다. 현재 호스트는 환경 변수에서 게시 자격을
> 불러오지 않으며 이전 액세스 토큰 변수를 작업자 생성 전에 제거한다. 현재 지원 경로와
> 제약은 아래의 네이티브 게시 및 2026-12-12 발행 단계 절을 따른다.

The native publishing action accepts user OAuth grants supplied for the
current process and sends each checked destination's independently prepared
plan through iiSocialIntegration on a worker. Grants remain session-only and
are never placed in the IISC document, view properties or result messages.
Before sending any destination, validate every selected plan and grant; then
retain each destination's individual outcome, including partial or unknown
results, without automatically retrying. Retain the staged media for the
duration of the worker request even if the document or visible view changes.
The Publish button is enabled only when media and grants for all selected
supported destinations are available. No network request occurs until the
user invokes Publish.

The current native host can receive an already-authorized user grant through
process environment variables. For each platform use the uppercase platform ID
in `DREAMSCAPES_PUBLISH_<ID>_ACCESS_TOKEN` and provide its actual granted scopes
in `DREAMSCAPES_PUBLISH_<ID>_SCOPES` (space or comma separated). Optional
`TARGET_ID`, `INSTANCE_URL`, `API_VERSION`, `ALLOW_BILLABLE` and
`ALLOW_THREAD_REPLIES` values use the same prefix. X billable access and thread
reply entitlement are enabled only by an explicit `1`, `true` or `yes` value.
The host consumes and removes the access-token variables before creating its
workers. The provider validates scopes and destination requirements at
submission. This interface does not acquire, refresh or persist OAuth grants;
interactive account linking remains unconnected. Providers requiring publicly
reachable media cannot use the current local PNG staging by itself.

While the publishing view is visible, the current IISC frame is prepared as
temporary PNG media on a worker for the platform review plan. Publication
metadata orders canvases and supplies their captions and alternative text;
when no explicit canvas list exists, its visible artboards or its root
canvas are used in document order. The staging files are temporary provider
inputs: the IISC document and its shared metadata remain the source of truth.
The current frame is a still image, not a video export. Document replacement,
visual edits, frame changes, a changed canvas list or hiding the view retire
the prepared result. Older worker completions cannot replace newer state.
Changing titles or platform options does not rerender pixels. Preparation
does not authenticate or send any network request, and an unavailable
renderer, invalid canvas reference or exceeded limit is reported explicitly.
Each image is checked against the codec's dimension and pixel-byte limits
before rendering; configurable canvas-count, combined-pixel and encoded-byte
limits bound a preparation batch. Retiring the final lease removes its private
staging directory. Switching or detaching the media model during an observable
update leaves the latest view state authoritative.

The native Thread switch reads and writes the existing common
`publish.destination.<platform>.sequence` IISC setting, using the legacy
`Thread` and `Separate posts` values. Missing settings retain the provider's
automatic policy; opening a target does not write to the document. Metadata
edits update the in-memory publication plan without discarding prepared media;
a visual edit, frame change or document replacement invalidates that media. Unknown settings
and other platforms' settings are preserved. A plan is not an account connection
or an upload; transmission requires a configured grant and an explicit Publish action.
The existing Save draft action delegates to the same canvas file service as
the editor. It is available only for an unsaved document when that service can
save its working `.iisc` or offer Save As. Publication metadata and the canvas
are committed together; choosing Save draft never sends a social post.
Each destination checkbox independently reads and writes the typed boolean
`publish.destination.<platform>.selected` in the same `.iisc` metadata. An
absent setting is unselected; an unrecognized value is reported without
being coerced. Opening a destination review changes only the active panel and
does not silently select or deselect it. A destination selection does not
imply an account connection or enable an upload.
The plan also reads the existing per-target sequence, attachment grouping,
caption, numbering, repeated-introduction and text-splitting settings. Shared
title, description, credits, mentions, tags, link, visibility and content flags
feed the plan, with supported destination overrides taking precedence. Unknown
or incorrectly typed saved review options are reported rather than silently
used as defaults.
The destination review fields use the actual document's shared title,
description, tags and link as inherited values and expose explicit per-target
overrides. Sequence, attachment grouping and the caption, numbering,
introduction and text-splitting options are written in their existing typed
IISC settings. Reset removes only the selected override and restores the
inherited or automatic value. Opening or changing a target is view state;
retired field callbacks cannot edit a different target or replacement document.
The available fields also follow the destination: X and Threads expose their
reply rules, X exposes AI disclosure, Mastodon exposes sensitivity, content
warning and language, Pinterest exposes its video cover URL, and YouTube
exposes video category, audience, synthetic-media and notification settings.
They affect the local plan only; credentials and account configuration are
not stored in the canvas.
These controls prepare a plan only and cannot connect an account or publish.

## Generation preference provider contract

The About category displays the current CMake project version as read-only
application information. It is generated from the build configuration rather
than copied into a product-specific style or preference value.

The Image, Video, Audio and Agents preferences project the existing native
`generation-models.conf` values. The file is read and saved on a dedicated
worker, using the existing UTF-8 quoted format, including legacy Windows CRLF
files. Edits are serialized and coalesced; a failed write remains an unsaved
draft and reports the error. The provider preserves other categories and
refuses to overwrite a detected external file change. Reloading intentionally
discards the unsaved settings draft; the model exposes that operation, while
the current view instructs the user to restart after a conflict. Image and
Video default-model selectors use the same Society catalogue as generation,
respect each model's eligible media types, and allow clearing the default.
An unavailable saved identifier is displayed without replacing it; the selector
is disabled while the catalogue is unavailable. A successful selection is
saved through the same worker and updates non-overridden session defaults.
A malformed file is never silently replaced. Accepted pending writes
are drained on shutdown independently of canvas and storage work. An edit that
would exceed the format's one-megabyte read limit is rejected before writing.

The Home and advanced generation selectors share one model-catalogue
projection. Image and Video retain separate selected model identities; a
stored default is adopted only when it is present and eligible. Switching a
selection changes the draft only and never begins inference. A missing catalogue
keeps model selection and generation unavailable. If catalogue publication is
rejected during another snapshot notification, both the internal catalogue and
its selections retain the last accepted state.
The desktop catalogue receives its Models inventory from the Society daemon.
An app worker uses iiLocalDiffusion's bounded metadata inspection for locally
resident models and honors stored modality
overrides; local Diffusers packages are listed once instead of listing their
internal weight files separately, and the Society VAE category is excluded from
the main model selector. Entries with no recognized modality retain the
existing image fallback. Classification is not a guarantee that an engine can
load a model. Remote-only models are not connected to this catalogue. The
native image generation provider uses the captured local model identity.

Preference field callbacks belong to the currently displayed projection. A
retired field from an earlier category, provider snapshot or model-choice list
must not write a setting after the view has been rebuilt.

Once values have been read or saved, the existing Home generation draft
receives the image and video prompt defaults. Switching media adopts the matching
default only while that input still contains the previous default; a prompt the
user has edited stays unchanged. Applying a default does not start inference.

The editor, file browser, publishing and preferences routes use owner-thread
native C++ presentation models and LVUI controls. File and frame work is
dispatched to a bounded native runtime; service failures are shown explicitly.
The models do not create placeholder files, simulate uploads or present
unknown metadata as fact.

The editor and publishing views share an iiSharedCanvas document session.
Attaching a document validates a detached `.iisc` snapshot. Selection, timeline
seek, active panel and view options are transient presentation state and do not
write or change the document. An explicit layer or publication metadata edit
updates the in-memory document through iiSharedCanvas and marks it unsaved;
it does not silently write the source file. Rejected edits preserve the last
accepted state. Publishing retains unknown shared metadata and does not upload
without an attached publishing and account service.

The editor's File tool has Information, Contents and Storage views backed by
the existing file-panel schema and active document/file session. The complete
schema is visible; fields not supplied by the current native providers remain
explicitly unavailable. See [NativeFileInspector.md](NativeFileInspector.md)
for the current projection and repeated-record limit.

Canvas rendering observes a separate visual revision. Publication title and
description edits still mark the document dirty and increment its document
revision, but do not enqueue a new frame render. Attaching a document and
changing layer appearance, visibility, range or structure do advance the
visual revision; seeking a frame remains transient presentation state.

The Select tool uses the active canvas frame and the selected static vector's
actual geometric bounds to present eight transform handles. Pointer movement
previews the outline of a move or resize without editing the document; the
artwork frame updates after release commits one layer transform. Cancel,
selection change, document replacement or
leaving the tool discards the preview. Selection uses the uppermost visible
vector whose transformed bounds contain the pointer. Layers with motion,
artboard clipping, dynamic sources or unsupported geometry remain unchanged. Clicking empty
canvas space clears the selection without changing the file.
Completing a new shape activates Select; choosing a shape in Elements or
returning to the Elements tool resumes drawing with the last selected shape.

The Background / Mask lasso creates a new vector mask on the selected static
artwork layer. The temporary pointer path is presentation state; the closed
path is committed as one mask-stack edit after release. New masks use the
existing Add / union mode, and users may change their combination afterwards.
Cancel, document replacement or leaving the tool discards the path. The first
implementation rejects animated, artboard-clipped or singularly transformed
layers instead of applying a mask in the wrong coordinate space.

Render and I/O workers borrow an immutable, shared document snapshot. Frame
seeks and repeated reads do not copy raster data. Single-operation edits detach
when a worker still holds the preceding snapshot; multi-object structural edits
prepare a separate document candidate so they can be committed atomically.
Preparing those candidates can copy large assets on the owner thread. A separate
document generation distinguishes switching files from editing one document.

The editor frame presenter uses iiSharedCanvas' latest-request-wins render
queue. Render work is dispatched off the view thread, and completed pixels
reach the LVUI image on the owner event loop. While another frame of the same
document is rendering, the last completed image remains visible; changing
documents clears it immediately. Stale render completions are discarded.

The editor view derives canvas size, frame range and layer identities from the
attached document, never the example imagery or tracks in Figma. Timeline
playback uses the document's rational frame rate and a monotonic clock; late
ticks skip to the current frame instead of queuing stale frames. Playback ends
on the last frame, pauses on a manual seek, document switch or editor exit, and
does not modify the document. Rendering retains the preceding completed image
while the newest frame is being prepared. Canvas pointer tools temporarily
decline input while a replacement frame is pending, so their coordinates never
refer to retained pixels from an older canvas revision. Some remaining editing
tools are not yet connected. The publishing route derives its platform list and
review limits from iiSocialIntegration; its plan can split a supplied source,
and a document revision invalidates prepared media. The plan does not grant
account access; the explicit Publish action invokes the native provider with
configured session grants. Its canvas preview uses a separate,
viewport-sized asynchronous iiSharedCanvas frame presenter for the active
document and frame. The presenter is active only while the publishing route is
visible, retains the last completed frame during a render, and is canceled when
the user leaves. Its preview is separate from the frame media prepared for the
platform review plan and does not itself upload a post.

The desktop browser reads the selected drive through the Society daemon. Open
asks it to prepare a supported `.iisc` or still-image file and hands the
verified local path to the editor. The Storage preference shows the
daemon-selected path. Home's View all actions open Files or Generation History,
which use the same provider. Generation prompt and Image/Video defaults use the
local preferences file. Interactive social account authorization is outside
this storage connection.

The native generation migration must keep a session-owned queue separate from
the views and from the Society files that completed jobs produce. A submission
captures its parameters and model identity before it enters the queue. Jobs run
in order on a worker, report only actual engine progress, and deliver completed
outputs to the owner event loop without erasing earlier outputs if a later job
fails or is cancelled. Cancelling a waiting job prevents it from starting;
cancelling a running job requests cooperative cancellation. Late worker events
cannot change a retired or replaced job. The queue must not invent a backend,
success, progress percentage, or output path when a provider is unavailable.
Cancellation exposes both an atomic flag for in-process SDK operations and a
stop token for iiSDK process communication, so either backend receives the same
request without polling the view thread.
The desktop SDK-worker adapter must pass one bounded JSON request without a
shell and accept completion only from a matching `iild-worker-result-v1`
message after `iild-worker-v1` readiness and a successful process exit.
It must parse chunked stdout and stderr without unbounded buffering, forward
only validated SDK progress events, retain a bounded diagnostic tail, and
terminate the owned worker process on cancellation. A missing or malformed
result is a failure, not a completed generation. The protocol adapter does not
resolve model identities, prepare outputs, or publish files; those remain
separate provider responsibilities. The worker runner invokes preparation,
transport and publication in that order on a worker. Only a successfully
committed output is passed to the review session. If a later publication fails
or the job is canceled, earlier committed outputs remain visible. Invalid UTF-8
and embedded zero bytes in diagnostic output are replaced for the selectable
failure report; log retention is bounded to the latest 16 KiB. The queue also
preserves the beginning and end of unusually long provider failures within its
64 KiB limit, without cutting a UTF-8 sequence or dropping the last log event.
The native application discovers the installed iiLocalDiffusion worker in the
background and connects image and video requests to it. Only parameters
implemented by these adapters are forwarded; other edited settings return an
explicit error. Social-media account connections and social publication still
require providers. The worker and publication contracts are covered with
synthetic fixtures; those tests do not establish that a particular installed
model or hardware can successfully generate an image or video.
The model catalogue captures the daemon-selected drive and local source file
identities on its worker. An image checkpoint or directory package resolves
against the same selection before execution and result publication. A changed,
removed, redirected or newly added package member invalidates the captured
reference; the application must not silently run a replacement model. These
filesystem identities detect ordinary replacement and edits, not deliberate
forgery of filesystem metadata.
An image worker request is prepared on a worker from that captured reference.
It preserves the prompt, negative prompt, dimensions, batch count and seed as
individual arguments, and lets the SDK choose the model route. Quick generation
retains SDK model defaults; an advanced request supplies its explicit sampling
values. Any edited setting for which this adapter has no implementation must be
rejected with its name before the worker starts. A private temporary directory
is owned by the request and must not replace the user's model or existing output.
Before an image enters Society history, its worker record, path containment,
SHA-256, decodability, dimensions and expected batch count are checked. The
captured model and selected history section are revalidated before publication.
Each destination is exclusive. The PNG preserves its existing chunks and gains
the generation recipe in `Dreamscapes.Parameters`; a seed is called resolved
only if the worker actually reported it. Once inference has produced files,
failure or cancellation retains the private output for recovery; a successful
publication releases that staging directory. If the staging directory cannot
be inspected, its contents are conservatively retained and its location is
included in the session report.
If cancellation leaves uncommitted generated files during a live session, the
canceled job exposes a Details action containing the recovery location. It
remains a canceled job; already committed outputs remain visible independently.
The in-memory queue and its recovery report do not survive application exit.
Each committed output also schedules a refresh of the Society history model,
so the Home and history projections see the saved file without changing the
review session's selected results. In the current review session, the captured
model label, prompt, validated dimensions and submitted settings accompany each
result. A seed is displayed only when the worker record supplies a valid
resolved seed; device and elapsed time remain unavailable unless reported.
An image worker's nonnegative 64-bit reported seed remains valid even if a
random batch crosses the 32-bit input limit.
Worker discovery checks `IILD_GENERATOR_EXECUTABLE` first, then the explicit
`DREAMSCAPES_DIFFUSION_EXECUTABLE` build setting. If neither is set, it prefers
the launcher in the build's iiLocalDiffusion package and uses the per-user SDK
when that launcher is unavailable. A missing explicit launcher is reported.
Windows script launchers require an absolute `IILD_PYTHON_EXECUTABLE`. The
selected image worker must accept `--hires-fix` and `--no-hires-fix`. Discovery
runs off the UI thread. The first generation request starts the worker.
Video requests must use the same captured Society model identity and worker
protocol. Each requested video is generated and published independently in
order; cancellation or a later failure must retain earlier committed videos.
With an explicit seed, successive videos use that seed plus their zero-based
batch index, matching the existing generation contract. A batch that would
overflow the unsigned 32-bit seed range is rejected before starting a worker;
random-seed batches let the SDK resolve each video's seed separately.
Home rejects an explicit seed that cannot cover its selected batch before
queueing a job, and clears the explanation when the user corrects the draft.
The Video viewmodel prevents submission while camera motions conflict, an
explicit seed cannot cover the requested batch, or sequential offload conflicts
with CPU text encoding or VAE tiling. It explains the constraint in the existing
generation status area. Correcting the draft restores the
Generate action without altering the accepted settings of other fields.
The adapter must preserve every supported video setting or report an unsupported
setting before inference. It must validate the SDK's completion record, output
dimensions, frame rate, frame count, file size and SHA-256 before an exclusive
Society history commit. The SDK's verified-decode field is evidence supplied by
the worker, not an independent playback test by Dreamscapes.
Sequential video offload explicitly requests the SDK's `--low-vram` mode and
requires CPU text encoding and VAE tiling, which that mode enforces. An older
installed SDK without the flag reports a worker error instead of silently
claiming low-VRAM execution. The connected native playback provider can play
video results, but a generated video need not contain a poster. The history
projection does not yet restore the video worker's detailed sidecar metadata.
The queue-to-review projection supplies the existing LVUI queue, Home queue,
and result-selection models with actual session jobs and committed outputs.
Progress-only updates do not replace the result list. Filtering a job changes
the review projection, not the queue or the files.
The generation progress route uses the same queue, result selection, and
Quick Generate draft as the submitted job; the Society history route remains
a separate result source.
When a provider reports failure, the queue can open the existing selectable,
copyable failure view with the submitted settings, observed stage, and original
provider error. A provider error is evidence, not an inferred root cause or an
agent analysis.

The review gallery receives the application's asynchronous native file-image
resolver, so a supplied local result can display its preview without reading
or decoding it on the view thread. A missing history provider remains an
unavailable feed; attaching the resolver alone does not populate results.

Canvas file access uses iiSharedCanvas native working-file transactions and
iiFileProvider source identity. Reads preserve both native snapshots and
working files. Saving an existing working file rejects a changed identity or
revision; creating a destination is exclusive and never overwrites another
file. Legacy packed snapshots remain unchanged and require a new destination.
All file access is a worker-thread responsibility.
The file view model serializes open and save requests, then delivers their
results to the owner event loop. An edit made while a save is in flight stays
dirty. A document replaced during a request must never receive that request's
result or file association. The application's native file dialog and editor
Open, Save and Save As actions use this model. The selected Society directory
can use the same open path. Unsaved work cannot be silently replaced.

The New Canvas route uses the existing canvas preset catalogue and validation
rules to create an unsaved in-memory iiSharedCanvas document. Creation must not
overwrite another unsaved document or write a file. Unit conversion and
background selection operate on the draft. Custom dimensions stays below the scrollable category list.
The catalogue is loaded on entry to New Canvas rather than at application
startup; changing a dimension does not rebuild an unchanged preset list.

The editor Text tool uses the catalogue defaults for content, font, size and
color. Enter text, choose the typeface and color, then click the canvas to
create a selected, saveable static vector layer. The canvas coordinates are
mapped through the same fitted preview as the other editor tools. A document
replacement, view change, or intervening edit cancels an unfinished placement.
On macOS, Core Text shapes Unicode and supplies vector glyph outlines; missing
outlines, a text box that does not fit, and more than 128 visible glyphs are
reported instead of silently omitting content. Text is stored as vector paths,
not editable text metadata. Other platforms report that outlining is unavailable
until a platform provider is connected. Text-role presets and the additional
layout and appearance options from the original panel are not yet implemented.

The visual references are Dreamscapes editor `353:22614`, tool panel
`353:22022`, publishing `1267:4554`, and preferences `353:5587`. The file's
`Storage (Society mirror)` page had no frames when inspected; the existing
product file-browser contract is the available reference for that route.

Model and windowless iiGUI tests cover injected data binding, user commands,
rejected edits, navigation and changes to view state. These tests do not launch
the app, use real account credentials, upload content or prove visual parity or
end-to-end device behavior. The other migrated view stubs remain static.

시작 라이선스 검사는 기기 식별과 Society 로컬 채널을 포함해 900ms에 최초 판정
기한을 둔다. 지연 시 열람 전용을 유지하고 활성 세션의 후속 결과로 권한을 갱신한다.
정상 이벤트 루프와 OS 스케줄링이 전제이며, 합성 판정 검사는 설치된 데몬이나
실제 계정의 검증을 대신하지 않는다.

## 열람 전용 권한 기반과 남은 라이선스 연결

`DocumentSession::setReadOnly()`는 창을 소유한 호출자가 소유 스레드에서
전달하는 권한 상태이다. 열람 전용인 동안 기존 문서의 열기, 아트보드와 레이어
선택, 타임라인 탐색은 허용한다. 문서 편집과 실행 취소·다시 실행은 거부하며
문서의 변경 내용과 이력을 보존한다. 저장·다른 이름으로 저장, 아트보드 내보내기,
결과 파일 저장, 게시 및 새 생성 요청은 허용하지 않는다. 생성 버튼과 저장·내보내기
가능 상태도 이 권한을 반영한다. 권한이 복구되면 기존 이력과 작업 초안을 유지하면서
사용 가능한 작업을 다시 제공한다. 저장하지 않은 문서는 다른 문서로 조용히 교체하지 않는다.

권한이 제한되면 대기 중인 생성 작업과 내보내기·결과 저장을 취소하도록 요청하고,
아직 응답하지 않은 내보내기 대화상자를 무효화한다. 이미 실행 중인 파일 쓰기와
외부 게시는 협조적 취소 범위를 넘어 완료될 수 있으므로, 이 기반만으로 전환 시점의
모든 부수 효과가 즉시 중단된다고 보장하지 않는다.

2026-12-12 소스에서는 이 권한을 계정별 체험 이력과 SOC-4 서명 판정에 연결했다.
미보유 응답의 `license: null`을 Society 디코더에서 허용하며, 셸 초기화 전
`--iisaccson-stdin` 생성 경로에도 동일한 체험·유료 권한 검사를 적용한다. 계정 서버,
Society와 앱의 자동 검사는 통과했으나 운영 계정과 설치본, Windows 및 Linux 실행은
검증하지 않았다. 모바일 중개 경로와 Windows Store PFN은 미완료이다. 이미 실행 중인
쓰기와 외부 게시의 협조적 취소 한계는 위 설명과 같다.

2026-12-11 macOS arm64 `build/`에서 검증 ON과 OFF 전체 빌드가 통과했다. ON에서
실제 창을 띄우는 세 검사를 제외한 자동 회귀 검사 172개와 관련 핵심 검사 8개가
통과했고, 원래 OFF 설정으로 복원한 뒤 핵심 검사 4개도 통과했다. 검사는 주입된
판정과 가짜 작업자를 사용했으며 실제 체험판, 계정, 갱신, 라이선스 서비스, GUI
조작 또는 모델 추론을 검증하지 않았다.

## 실제 생성 현황 화면

[Figma 생성 현황](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=1978-4099)을
기준으로 `review` 경로를 LVUI와 iiGUI의 실제 생성 세션에 연결한다. 왼쪽은 실행·대기·
완료 작업 수와 가로 폭을 채우는 결과 썸네일을 표시한다. 생성기가 현재 작업의 실제
미리보기를 `QueueProgress::previewSource`로 보고할 때에만 그 미리보기를 목록과 중앙에
표시하며, 보고하지 않은 프레임을 만들지 않는다. 포스터가 없는 영상이나 미리보기
소스가 없는 결과는 선택 가능한 대체 타일로 남긴다. 중앙은 선택된 실제 이미지 또는
영상을 표시하고, 재생 공급자가 연결된 영상에는 기존 재생 제어를 제공한다.

명시적인 선택이 없으면 새로 확정된 결과를 따라가고, 사용자가 선택한 결과는 새 결과가
도착하거나 Quick Generate로 다른 작업을 대기열에 추가해도 유지한다. Quick Generate는
홈과 같은 초안과 생성 명령을 사용하며 활성 현황 화면을 다시 만들지 않는다. 기존 결과
검토 화면은 `Review all`에서 열 수 있다. 좁은 창에서는 Results, Preview, Details를
전환하며 결과를 고르면 미리보기로 돌아간다. 실패 상세와 실행 작업 취소도 실제 큐에
전달한다. 별도 문서가 열린 상태에서도 이 경로는 생성 현황을 셸에 직접 마운트한다.

인스펙터는 선택 결과가 제공한 생성 모델, 확인된 시드, 샘플링 설정과 프롬프트, 출력
크기·비율 및 영상 길이·프레임 속도를 표시한다. 새 PNG의 색상 형식과 샘플 비트 깊이는
검증된 PNG 헤더에서 읽는다. 미기록 항목은 `Not recorded`로 표시하고, 요청에 사용된
임의 시드를 실제 결과의 확정 시드로 간주하지 않는다. 실행 미리보기의 진행 단계나
작업 상태는 제공된 값만 사용한다.

결과에 명시된 로컬 `linkedDocumentPath` 또는 로컬 `file://` `documentSource`가 있을 때만
파일 작업자에서 `.iisc` 스냅샷을 읽어 형식, 캔버스, 레이어·에셋, 아트보드, 타임라인,
생성 데이터와 저장 리비전을 투영한다. 생성된 PNG에 `.iisc`가 자동으로 만들어지거나
연결된다고 가정하지 않는다. 선택이나 경로가 바뀐 뒤 도착한 이전 읽기 결과는 버리며,
읽을 수 없는 문서는 `Unavailable`로 구분한다. 파일과 열린 편집 문서는 수정하지 않는다.
현재 Dreamscapes 빌드가 연결한 iiSharedCanvas 설치본은 형식 1.22까지 지원하고 최신
색상·픽셀 종횡비 API를 포함하지 않는다. 그 설치본이 읽지 못하는 최신 `.iisc` 정보는
사용할 수 없으며, 최신 API가 연결되면 해당 문서의 색상 정보도 투영한다.

2026-12-11 macOS arm64 `build/` 전체 빌드와 창을 직접 띄우지 않는 자동 회귀 검사
171개가 통과했다. 검사에는 실제 임시 `.iisc` 읽기, 오래된 읽기 결과 폐기, URL 경로,
실행 미리보기, 이미지·영상 타일 입력, 셸 마운트, 좁은 창, 기존 검토 화면 전환과
Quick Generate 재요청이 포함된다. 실제 앱 창 조작, 모델 추론, 운영 서비스 연결과 다른
플랫폼 실행은 수행하지 않았다.

## 정밀 에디터 복원 진행

[기존 에디터 디자인](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=353-22614)을
기준으로 실제 앱의 편집 경로에서 네이티브 캔버스, 세로 도구 모음, 타임라인과
인스펙터를 직접 표시한다. 아트보드 탐색, 이미지·영상 생성과 내보내기는 기존 문서
컨트롤러를 주입해 인스펙터에서 열며, 창이나 문서가 교체될 때 이전 콜백이 새 창을
변경하지 않도록 수명을 제한한다. 아이콘과 크기는 LVUI 컴포넌트와 공통 메트릭을 쓴다.

Elements 인스펙터는 선택한 정적 벡터의 위치, 회전, 크기, 불투명도와 단색 채우기를
실제 문서에 반영한다. 위치는 벡터 로컬 경계의 원점을 기준으로 하며 회전은 그 원점을
유지한다. 선택 또는 문서가 달라지면 이전 입력을 적용하지 않는다. 지우개는 선택한
비트맵에 실제 소거 스트로크를 적용하고, 자동 보정은 기존 빛 분석의 초안과 적용
경로를 사용한다. 이 편집들은 기존 문서 이력에 참여한다.

복원은 아직 완료되지 않았다. 기존 Figma의 카메라·사진, 리터치와 채우기 도구는
네이티브 도구 모음에 연결되지 않았고, 보기 설정 줄과 기존 인스펙터의 전체 옵션도
복원되지 않았다. Elements의 추가 속성은 정적 벡터에 한정되며, 자동 검사의 성공을
모든 도구와 플랫폼의 동작 완료로 해석하지 않는다.

2026-12-11 macOS arm64에서 iiSDKBuilder 컴파일 전용 빌드와 `build/` 전체 빌드,
자동 검사 175개가 통과했다. 실제 창에서는 별도로 만든 저장하지 않은 캔버스에서
도형 생성, 위치·회전·불투명도 입력과 실행 취소, 아트보드와 이미지 생성 패널의
표시를 확인했다. 실제 모델 추론과 카메라 장비는 검증하지 않았다. 일반 실행 시
구버전 iiSharedCanvas 설치본이 먼저 로드되어 심벌 오류가 발생하는 경우가 있었고,
검증 중 개발용 라이브러리 탐색 경로를 지정했다. iiSDKBuilder 패키징은 서로 다른
`libLVUINative.dylib` 사본 충돌로 실패했으므로 독립 배포 패키지는 검증되지 않았다.

## Preference의 소셜 발행 연동

[Integration 목록과 검증](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2015-5162),
[Mastodon 설정과 결과](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2017-5387),
[Pinterest 설정과 결과](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2017-5576),
[수동 게시 인계](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2000-7595)를
기준으로 플랫폼별 경로를 구분한다. iisacc 공용 개발자 앱의 서버 중개 발행은 이 경로에서
사용하지 않으며 기존 iisacc 프로필 계정 연결과 별개이다.

- **Mastodon**: Integration에서 이용자가 `https://` 서버 원점을 입력하면 해당 서버의
  버전이 4.3 이상인지 확인하고 서버별 앱과 이 기기의 임시 콜백 주소를 등록한다.
  이용자가 브라우저에서 승인하면 앱이 콜백과 일회용 코드를 받아 `state`를 대조한다.
  콜백이 동작하지 않으면 `Open manual authorization`으로 다시 시작하여 표시되는
  코드를 직접 붙여 넣을 수 있다. 앱은 S256 PKCE로 코드를 교환하며
  `write:statuses`, `write:media` 권한을 확인한다. 새 연결에서는 사용자 계정 확인을
  위한 최소 `profile` 권한도 요청한다. 직접 입력하는 주소는 경로·사용자
  정보를 포함하지 않는 ASCII 호스트와 선택적 포트이다. 이전 서버와 IPv6 리터럴은
  현재 이 설정 경로에서 지원하지 않는다. 절차는 [Mastodon 인증 문서](https://docs.joinmastodon.org/client/authorized/)와
  [서버별 앱 등록](https://docs.joinmastodon.org/methods/apps/)을 따른다.
- **Pinterest**: 이용자는 자신이 소유한 개발자 앱의 ID와 비밀을 입력하고, 해당 앱의
  콜백 주소를 Pinterest에 직접 등록한다. `Prepare device callback`으로 기기 주소를
  준비하고 `Copy callback URL`로 주소를 복사하여 정확히 등록한 후 승인하면, 앱이
  콜백을 받아 `state`를 대조하고 토큰을 교환한다. 주소에는 임시 포트가 포함되므로
  설정을 취소하거나 다시 준비한 경우 새 주소를 등록해야 하며, 승인 완료까지 앱을
  유지해야 한다. Pinterest 문서는 로컬 주소를 테스트 사례로 설명하므로 운영 앱에서
  이 기기 주소가 허용되는지는 확인되지 않았다. 허용되지 않으면 이용자가 제어하는
  등록된 HTTPS 콜백 주소를 입력하고, 승인 후 그 지점이 받은 전체 URL을 앱에 직접
  붙여 넣는다. 이 앱에는 호스팅 콜백 서비스가 없다.
  조회한 보드에서 하나를 선택하면 그 보드에 게시한다. 페이지당 250개씩 최대
  10페이지를 조회하며 초과하면 연결을 완료하지 않는다. [인증 절차](https://developers.pinterest.com/docs/getting-started/set-up-authentication-and-authorization/)와
  [콜백 등록 조건](https://developers.pinterest.com/docs/getting-started/connect-app/)이 적용된다.
  앱의 승인과 접근 등급은 Pinterest가 결정하며 Trial 결과는 공개 배포를 보장하지 않는다.
  게시 수락 시에도 접근 등급에 따라 공개 범위가 다르다는 안내를 표시한다.
- **X, Facebook, Instagram, Threads, Tumblr, LinkedIn, YouTube, Pixiv, ArtStation**은
  현재 플랫폼 사이트에서 이용자가 직접 게시한다. 소유 개발자 앱의 사용 정책이나 필요한
  접근·미디어 경로가 확인되지 않은 플랫폼도 여기에 포함한다. 저장된 토큰이나 환경 변수가
  있더라도 이 대상에 대한 자동 전송은 허용하지 않는다. 이는 모든 플랫폼에서 이용자별
  자격 증명이 금지되었다는 뜻은 아니다.

### 연동 및 발행 자격 확인

새 Mastodon 연결이나 Pinterest 보드 선택을 완료하면 앱이 검증을 시작한다. 이미 저장된
연결은 Integration 목록의 `Check` 또는 설정 화면의 `Reload saved account`로 다시 확인할
수 있다. 진행 상태와 결과는 목록과 해당 설정 화면에 표시하고, Publish 대상 목록에도
같은 결과를 반영한다. 수동 게시 대상은 자동 API 검증을 제공하지 않는다고 표시한다.

- **Mastodon**: `profile` 또는 이에 해당하는 읽기 범위가 있으면 읽기 전용
  `GET /api/v1/accounts/verify_credentials`로 사용자 토큰을 확인한다. 이 범위가 없는
  이전 연결은 `GET /api/v1/apps/verify_credentials`로 토큰 수락만 확인하며 사용자
  계정이 확인되었다고 표시하지 않는다. 사용자 확인이 필요하면 재연결해야 한다.
  발행에 필요한 쓰기 범위는 로컬에 기록된 권한을 확인한다. [계정 확인 API](https://docs.joinmastodon.org/methods/accounts/#verify_credentials)와
  [앱 확인 API](https://docs.joinmastodon.org/methods/apps/#verify_credentials)를 따른다.
- **Pinterest**: 읽기 전용 `GET /v5/boards/{board_id}`로 선택한 보드에 접근할 수 있는지
  확인하고, `boards:read`와 `pins:write`는 로컬에 기록된 범위를 확인한다. 보드를
  읽을 수 있다는 결과만으로 해당 보드에 Pin을 쓸 수 있다는 사실이나 Pinterest의 앱
  접근 등급을 증명할 수는 없다. [Pinterest 인증 범위 문서](https://developers.pinterest.com/docs/getting-started/set-up-authentication-and-authorization/)
  와 [보드·Pin 안내](https://developers.pinterest.com/docs/work-with-organic-content-and-users/create-boards-and-pins/)를 따른다.

검증은 게시물을 만들지 않는다. 인증 거부, 확인 요청에 대한 권한 거부, 보드 접근 실패,
호출 제한과 네트워크 오류를 구분하며, 오류 본문이나 토큰을 화면에 표시하지 않는다.
기록된 쓰기 범위는 OAuth 응답 또는 이용자가 가져온 로컬 권한의 내용이며 가져온 값의
진위를 별도 증명하지 않는다. 결과는 검사 시점의 스냅샷으로 프로세스에만 유지하며,
자격 증명이 교체되거나 제거되면 실행 중인 검사와 이전 결과를 폐기한다. 추후 권한 철회,
앱 심사, 발행량 제한, 미디어 조건과 실제 쓰기 허용은 검사 결과만으로 보장되지 않는다.
이 확인은 Publish 버튼을 새로 차단하는 조건이 아니며, 실제 게시 요청의 결과는 기존
Publish 결과에서 확인한다.

기기 콜백 수신기는 `127.0.0.1`의 임시 포트에만 열리고 허용된 경로, 요청 호스트와
일치하는 일회용 `state`를 확인한다. 코드를 한 번 수신한 후 중복 요청을 거절하고
수신기를 닫는다. 플랫폼 계정 비밀번호나 로그인 쿠키는 수집하지 않는다. 플랫폼이
제공하지 않는 개발자 콘솔 입력 자동화, 로그인 및 승인 처리는 수행하지 않는다.

Publish에서는 `Export media`로 준비된 모든 캔버스 PNG를 이용자가 고른 폴더에 저장한다.
기존 이름의 파일은 덮어쓰지 않으며 일부만 저장되면 저장된 개수를 표시한다. 대상의
`Review`를 선택하면 `Copy caption`으로 단일 게시물의 문구·링크·태그를 복사할 수 있다.
X와 Threads에서 해당 게시물이 한 건이고 URL이 허용 길이 이내이면 `Open with draft`가
공식 작성창에 그 문구를 전달한다. 여러 게시물이나 너무 긴 문구는 일부만 전달하지 않고
일반 사이트를 연다. 다른 대상은 `Open platform`으로 사이트를 연 후 이용자가 문구를
붙여 넣는다. 미디어 첨부와 최종 게시는 이용자가 플랫폼에서 완료하며 앱은 이 인계를
게시 성공으로 표시하지 않는다. YouTube에는 동영상이 필요하고 이 Publish 준비 경로는 현재 정지 PNG만 만든다.
수동 대상이 자동 게시 선택에 함께 포함되어 있으면 자동 제출을 막으므로, 수동 대상을
해제한 뒤 자동 대상만 제출하고 각 수동 대상을 별도로 마무리한다.

Apple Keychain은 동기화하지 않는 항목을 사용하고 Windows는 로밍하지 않는
`CRED_PERSIST_LOCAL_MACHINE`을 사용한다. Linux의 현재 iiAccountManager 보안 저장소는
사용할 수 없어 앱 내 OAuth 저장도 제공하지 않는다. Mastodon의 앱 비밀과 PKCE 검증자는
인증 중 메모리에만 두고, Pinterest의 이용자 앱 비밀·접근 토큰·갱신 토큰은 해당 기기의
보호 저장소에 보관한다. 입력 코드와 비밀은 제출 직후 화면 모델에서 지운다. 서버에는
전달하지 않으며 플랫폼 토큰 엔드포인트에는 해당 인증에 필요한 자격 증명을 전송한다.
Pinterest 권한은 앱 시작 시 또는 `Reload saved account` 실행 시 만료 5분 이내이면
갱신을 시도한다. 앱이 열린 상태에서 만료된 뒤에는 이용자가 다시 불러와야 한다.

기존 `Dreamscapes --publishing-import <provider>` 표준 입력 경로는 Mastodon과 Pinterest에
한해 유지한다. 현재 게시 실행과 계정 설정을 외부 에이전트에 제공하는 CLI 명령이나 MCP
서버는 구현하지 않았다. 사용자가 진술한 `credentialOwner`는 앱의 실제 소유자나 과금 주체를
증명하지 않는다. `--publishing-forget <provider>`는 로컬 항목만 삭제하며 원격 권한
철회는 이용자가 플랫폼에서 별도로 수행한다. 게시 응답이 불확실하거나 일부만 성공하면
그 대상의 재시도를 막고 플랫폼에서 확인했다는 명시적 동작을 요구한다. 이 차단 상태는
현재 프로세스 메모리에만 있으므로 앱을 다시 시작하기 전후에는 이용자가 원격 결과를
직접 확인해야 한다.

2026-12-12 macOS arm64에서 `build/` 전체 빌드가 성공했고, 실제 창을 여는 세 검사를
제외한 자동 회귀 검사 174개가 통과했다. 이 중 게시 검사는 모의 전송과 루프백 요청으로
앱 등록, PKCE·콜백 상태와 중복 수신 방지, 수동 인증 전환, 보드 선택·갱신, 로컬 저장
경계, 원고 전달·복사, 수동 내보내기와 재시도 차단을 검사한다. 자격 검사는 모의 응답으로
권한 범위, 거부·호출 제한·통신 실패, 교체된 계정의 지연 결과 폐기와 위젯의 `Check`
동작을 검사한다. 실제 앱 창, 실계정
OAuth·Keychain 접근, 플랫폼 심사와 실제 게시, Windows·Linux 실행, 배포는 검증하지
않았다. 이 결과는 모든 플랫폼에서 자동 일괄 발행이 가능하다는 주장이 아니다.


## 2026-12-12 Figma 발행 단계와 계정 요구 조건

이 변경은 요청된 열 가지 디자인의 공통 발행 흐름을 부분 구현한 것이다. 원본 게시물,
대상 선택, 플랫폼 옵션, 검토 네 단계는 LVUI와 네이티브 뷰모델로 연결된다. 원본 제목과
설명은 IISC에 저장되고, 플랫폼별로 지원되는 필드는 원본을 상속하거나 별도 값으로
대체하고 복원할 수 있다. 기존 직접 발행 경로는 예약을 지원하지 않으며, 아래 Buffer
경로는 별도 출시 조건을 충족한 뒤 Buffer 대기열을 사용한다.

검토 행은 실제 `iiSocialIntegration` 계획의 게시물 순서와 각 미디어의 원본 캔버스 번호,
대체 텍스트 및 답글 관계를 투영한다. 각 게시물의 텍스트는 개별 복사할 수 있으며,
작업자가 준비한 각 캔버스의 축소본 중 게시물 첫 번째 이미지를 보여 준다. 축소본은
임의의 디자인 예제가 아니라 실제 렌더 결과이며 출력 파일을 추가하지 않는다. X의
20개 캔버스는 정책에 맞게 다섯 게시물로 계획된다.

Pinterest에서는 이용자가 검토 화면에서 선택한 Pin만 전송한다. 선택은 IISC에 저장하지
않으며 문서나 원본 미디어, 연결 계정이 바뀌면 무효화한다. 모든 Pin을 자동 선택하지
않는다. 사용자별 키는 기기에 보관하는 기존 경로를 사용하며, 앱 승인과 개별 행동에
대한 동의 등은 [Pinterest 개발자 약관](https://developers.pinterest.com/terms/)을
따른다. 계정 또는 심사 조건이 충족되었는지는 모의 테스트만으로 입증되지 않는다.

Preference의 Integration은 공식 API 목록과 Pixiv·ArtStation 수동 경로를 구분하여
각 플랫폼의 요구 조건과 공식 안내를 연다. 플랫폼별 직접 로그인과 읽기 전용 권한 확인은 현재
Mastodon과 Pinterest만 연결되어 있다. X, Facebook, Instagram, Threads, Tumblr,
LinkedIn, YouTube, Pixiv, ArtStation의 이용자별 앱 인증과 대리 업로드는 아직 구현되지
않았다. YouTube는 [개발자 정책](https://developers.google.com/youtube/terms/developer-policies)의
클라이언트별 프로젝트와 자격 증명 제약 때문에 이용자별 Google 프로젝트를 임의로
연결하지 않는다. X 역시 [개발자 계약](https://docs.x.com/developer-terms/agreement)의
자격 증명 및 접근 등급 조건을 확인해야 한다. 플랫폼 안내를 열거나 클라이언트 소유를
사용자가 진술한 사실만으로 계정 승인이나 비용 귀속을 증명할 수 없다.

현재 원본 편집기는 제목과 설명 입력이며 Figma의 전체 서식 편집기는 아니다. 모든
미디어의 개별 썸네일 편집·재정렬, 플랫폼별 모든 세부 옵션, Pinterest Pin별 독립
메타데이터와 완전한 미리보기는 미구현이다. 준비 경로는 캔버스의 현재 프레임을 PNG로
만들므로 YouTube용 실제 영상 선택·업로드도 연결되지 않았다. 각 플랫폼의 이용자별
OAuth와 공식 API를 완성하기 전에는 열 가지 화면 전체와 전 플랫폼 대리 발행이 완성된
것으로 볼 수 없다.

2026-12-12 macOS arm64에서 iiSDKBuilder의 구성과 앱 빌드 및 `build/` 전체 빌드가
성공했다. iiSDKBuilder의 후속 패키징은 설치본과 Society 의존성 경로에 있는 서로 다른
`libLVUINative.dylib` 사본이 충돌하여 실패했다. 창 실행 검사를 제외한 자동 회귀
174개는 모두 통과했다. 이 검사는 가짜 전송과 위젯 트리를 이용하며 실제 앱 창,
실계정 로그인, 실제 업로드, 다른 운영체제 또는 설치·배포를 검증하지 않았다.

## Buffer 계정 연결과 대기열 전송 준비

이용자가 본인의 Buffer 계정을 OAuth로 연결하고 Buffer에 연결해 둔 조직과 채널을
명시적으로 고르는 별도 경로이다. SNS마다 이용자 개발자 키를 요구하지 않는다. 이용자의
Buffer 구독과 채널·게시 한도는 Buffer가 적용한다. 운영자 계정의 Free 플랜에서 공개
클라이언트 `Dreamscapes`를 등록했으며 계정 읽기, 게시물 읽기·쓰기와 에셋 쓰기만 허용하고
앱은 이 범위와 `offline_access`를 요청한다. 공개 ID와 정확한 HTTPS 콜백은
`resources/Buffer/public-client.json`에 있으며 클라이언트 비밀은 없다.

Preference의 Integration에서 Buffer 연결, 전체 콜백 주소 입력, 조직과 채널 선택,
자동 게시 또는 모바일 알림 선택, 대기열 확인과 기기 연결 해제를 제공한다. 검토 화면의
`Send to Buffer`는 선택한 채널과 플랫폼이 일치하는 단일 게시물을 전달한다. X, Threads,
Mastodon에서는 검토 결과가 연속 답글인 경우 여러 부분을 하나의 Buffer 스레드 요청으로
전달한다. 각 부분의 순서와 이미지, 대체 텍스트를 보존하며 독립 게시물 여러 개를
스레드로 바꾸지 않는다. 현재 프레임의 로컬 PNG 등 지원 이미지가 대상이며, AI 생성
표시와 대체 텍스트를 가능한 해당 필드에
전달한다. 이미지 한 장당 10 MiB 이내이다. 승인 대기, 초안, 예약 대기 및 알림 방식의
수동 게시 상태는 실제 SNS 게시 완료와 구별한다. 결과가 모호한 전송은 보안 저장소의
표식을 유지하고 Buffer 대기열을 확인했다는 이용자의 명시적 조작 전 재시도를 막는다.

이 경로는 아직 전 플랫폼 완성이 아니다. 독립 게시물 여러 개의 일괄 전송, Buffer
Pinterest의 보드 지정, YouTube 동영상 및 나머지 플랫폼의
세부 설정은 연결되지 않았다. 현재 앱의 Buffer 검토 계획에 없는 채널은 지원하지 않는다.
개인 Instagram과 Facebook 그룹의 알림 방식은 Buffer 모바일 알림을 받을 기기가 필요하고
이용자가 직접 게시를 완료한다. 기기 연결 해제는 로컬 토큰을 지우며 Buffer 측 앱 승인은
이용자가 Buffer에서 별도로 철회한다. 만료 토큰은 회전 전 기존 저장값을 무효화하고
새 토큰을 로컬 보안 저장소에 기록한다. 동시 실행한 여러 앱 프로세스 사이의 갱신과
중복 방지 잠금은 아직 구현하지 않았으므로 출시 전 해결이 필요하다. Buffer 전용 CLI,
Python API와 MCP 작업도 아직 연결되지 않았다.

등록된 콜백은 `https://iisacc.com/dreamscapes/buffer/callback.html`이며 해당 정적 파일은
iisacc.com 소스와 `resources/Buffer/oauth-callback.html`에 준비되어 있다. 2026-12-12의
운영 주소는 HTTP 404였고, 코드가 담긴 요청 URL의 CDN·서버 로그 및 캐시 정책과 운영
비용은 확인하지 않았다. 따라서 기본 빌드의 `DREAMSCAPES_BUFFER_CALLBACK_READY`는
`OFF`이며 인증을 시작하지 않는다. 콜백을 배포하고 응답 헤더·로그 처리·비용을 검증한
후에만 켠다. 정적 HTML은 외부 스크립트와 자산을 불러오지 않지만 이것만으로 CDN의
요청 로그나 브라우저 방문 기록이 삭제되는 것은 아니다.

[Buffer 업로드 개발 문서](https://developers.buffer.com/guides/hosting-media.html)는
Buffer에 직접 파일을 올리는 API를 설명하면서 서버에서 호출하라고 요구한다. 반면
[Buffer 고객지원 문서](https://support.buffer.com/articles/what-is-buffers-api-GtIYIQilz5)는
직접 미디어 업로드를 지원하지 않고 공개 URL이 필요하다고 설명한다. 데스크톱 공개
클라이언트에서의 직접 업로드 가능성·정책은 확인되지 않았으므로
`DREAMSCAPES_BUFFER_NATIVE_UPLOAD_APPROVED`도 기본 `OFF`이다. iisacc 공개 미디어
저장소를 만들거나 이 두 스위치를 운영용으로 활성화하지 않았다.

[Buffer 앱 제한](https://developers.buffer.com/guides/api-limits.html)은 이용자의
게시 플랜과 별개로 앱 클라이언트 전체에 공유되며 승인 이용자 수에 따라 변한다. 확인한
운영자 계정은 Free 플랜이지만 실제 트래픽, 콜백 호스팅 및 정책 변경까지 포함한 장기
운영비 0원은 검증하지 않았다. 고객의 Buffer 과금이 고객에게 귀속된다는 점만으로
iisacc의 모든 비용이 0원이라고 표시하지 않는다.

스레드 변경 전 2026-12-12 macOS arm64에서 iiSDKBuilder의 구성·앱 컴파일과 `build/` 전체 빌드는
성공했고 실제 창을 여는 세 검사를 제외한 자동 회귀 175개가 통과했다. Buffer 검사는
가짜 전송과 저장소로 OAuth 상태·권한, 조직과 채널, 미디어 요청, 대기열 상태, 제한,
모호한 전송의 재시도 차단 및 콜백 미배포 차단을 확인한다. iiSDKBuilder 패키징은 기존
서로 다른 `libLVUINative.dylib` 사본 충돌로 실패했다. 실제 앱 창, 이용자 Buffer OAuth,
SNS 채널 연결, 실파일 업로드, SNS 게시, Windows·Linux, 설치와 배포는 검증하지 않았다.
웹 정적 파일은 웹 빌드 결과와 일치하며 콜백·캐시·분석 정책 관련 검사 5개가 통과했다.

스레드 변경 후에는 기존 빌드 설정에서 해당 C++ 소스와 검사 소스를 다시 컴파일하여
`build/` 내부에 격리해 링크한 Buffer 집중 검사가 통과했다. 다섯 이미지의 두 부분
스레드, 단일 요청, 대체 텍스트, 채널 불일치와 지원하지 않는 스레드 차단을 가짜
전송으로 확인했다. 다만 최신 iiSDKBuilder 구성은 동시에 변경 중인 라이선스 SDK의
`iiLicenseManager::Trial` 내보내기를 기존 설치 경로에서 찾지 못해 중단되었으므로,
스레드 변경 이후의 정식 전체 빌드와 회귀 검사는 아직 완료되지 않았다.

설계는 [Buffer 환경설정](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2027-5710)과
[Buffer 전송 검토](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2028-4299)에 기록했다.


## 독립 생성과 긴 영상의 현재 범위

홈과 독립 Image·Video 화면에서 시작한 생성은 열린 문서와 선택된 캔버스를 생성 대상으로
지정하지 않는다. 해당 화면에서 고른 크기와 설정을 사용한다. 에디터에서 사용자가 명시적으로
캔버스 생성을 시작한 경우에는 선택한 캔버스와 문서 세대를 작업에 고정한다. 미저장 문서는
독립 생성 결과를 열 때 조용히 교체하지 않는다.

고급 Video 화면에서 30초를 넘는 길이를 입력할 수 있으며, 홈의 영상 길이 메뉴에서
`Custom…`을 고르면 기존 고급 Video 화면으로 이동한다. iiLocalDiffusion 0.6.3 워커는
기존 4,097프레임 상한과 기본 300초 인코딩 제한을 두지 않는다. 데스크톱 앱은 워커 옆의
`iild-generate.capabilities.json`에서 긴 영상 지원을 확인하고 자동 선택된 구형 워커를
거부한다. 호출자가 명시적으로 지정한 `IILD_GENERATOR_EXECUTABLE`은 호출자의 선택을
따른다. 현재 사용자 설치본의 갱신이나 실제 모델 추론은 수행하지 않았다.

지원되는 영상을 가져올 때 프레임과 오디오 타임스탬프를 순서대로 검사하고 압축 원본과
프레임 인덱스를 단일 `.iisc`에 내장한다. 메모리에 모든 디코딩 프레임을 저장하지 않는다.
에디터, 파일 썸네일, 결과 비디오 미리보기, 앱·CLI·MCP 내보내기는 필요한 프레임과 오디오
범위를 읽으며, 원본 영상이 삭제된 뒤에도 저장된 문서를 사용할 수 있다. 타임라인의 활성
오디오는 비디오 출력에 포함된다. 결과 미리보기의 여러 오디오 스트림은 한 작업 그룹에서
관리하여 공유 작업자를 모두 점유하지 않으며, 장치 오류는 재생 성공으로 표시하지 않는다.
앱에는 iiSharedCanvas Native 0.54.0과 iiVisualCodec Video 0.5.2 이상이 필요하다.

지원 범위는 임의의 모든 영상 형식을 뜻하지 않는다. 현재 가져오기는 일정한 프레임 속도와
고정 크기, 정사각 픽셀, 기본 표시 방향과 일반 모노 화면을 요구하며 자막·첨부·데이터
스트림, 지원하지 않는 공간 메타데이터와 모노·스테레오 외 오디오를 거부한다. 지원하는
컨테이너·코덱과 오디오 장치의 실제 능력도 필요하다. 길이별 고정 상한은 두지 않지만
문서 프레임 번호의 32비트 표현 범위, 단일 프레임·오디오 블록의 작업 공간, 생성 모델과
런타임의 메모리, 코덱·파일 형식 및 저장 공간 한도는 남는다. 전체 검사는 입력 길이에 따라
오래 걸릴 수 있다.

2026-12-14 macOS arm64에서 iiSDKBuilder 앱 빌드와 `build/` 전체 빌드가 성공했고,
실제 창 세 개와 시스템 클립보드 검사 하나를 제외한 자동 회귀 179개가 직렬로 통과했다.
4,200프레임과 AAC 오디오를 포함한 픽스처에서 원본 삭제 후 단일 파일 재열기, 마지막
프레임, 캡처된 캔버스 적용, 이미지·오디오 비디오의 앱·CLI·MCP 출력을 확인했다.
네 오디오 스트림의 미리보기 작업 경합도 가짜 출력으로 검사했다. 첫 병렬 전체 실행은
라이선스 검사의 900ms 초기 판정 시한을 지나 한 건 실패했으며 단독·직렬 재실행에서
통과했다. iiSharedCanvas 관련 검사 172개는 동일한 소스의 연결된 작업트리에서, iiVisualCodec
34개와 iiLocalDiffusion 관련 검사 5개는 각각 통과했다. 실제 앱·GUI·오디오 장치·모델
추론, Windows·Linux, 패키징·설치·배포와 외부 서비스는 검증하지 않았다.

## 플랫폼 내보내기와 Society 게시 초안

[캔버스 순서와 프레임 선택 내보내기](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2053-7372),
[Society 게시 초안](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2035-7851),
[Integration 상태](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2036-6057)를
현재 설계 근거로 사용한다. Society 시안의 여러 이미지 정렬과 풍부한 게시 메타데이터는
후속 설계이며 현재 구현 범위가 아니다. 기존 Buffer 시안은 보존하되 보관 상태로 표시했다.

- 내보내기 화면은 현재 문서에 표시된 캔버스에서 대상을 선택한다. 선택한 순서대로
  `01-`, `02-`부터 번호를 붙여 각 캔버스를 별도 파일로 순차 저장한다. 선택을 해제한
  후 다시 선택하면 순서의 맨 뒤로 이동한다. 기존 파일을 덮어쓰지 않으며 중간에
  실패하면 이미 저장된 파일과 오류를 알린다.
- `Media`에서 이미지 PNG와 비디오 MP4를 선택한다. 이미지에서 타임라인이 두 프레임
  이상이면 선택한 캔버스마다 별도의 슬라이더와 1부터 시작하는 프레임 번호를 표시한다.
  각 슬라이더가 지정한 시점의 이미지를 저장하며 선택은 원본 타임라인을 변경하지 않는다.
  문서를 바꾸면 이전 선택이 초기화되고 새 문서의 캔버스를 다시 선택할 수 있다.
- 비디오는 캔버스의 전체 시각 타임라인을 순서대로 인코딩한다. 음소거되지 않은 트랙의
  활성 클립이 있으면 타임라인의 배치·소스 위치·게인을 반영한 오디오를 혼합해 AAC로
  함께 저장한다. 오디오가 없으면 영상만 저장한다. 비디오 빌드는 iiVisualCodec Video
  0.5.1 이상과 AAC 인코더가 포함된 FFmpeg 키트를 필요로 한다. 필요한 코덱이 없거나
  오디오가 유효하지 않으면 오류를 표시하며 성공으로 처리하지 않는다.
- `Platform`에는 Original과 X, Facebook, Instagram, Threads, Pinterest, Pixiv,
  ArtStation, Tumblr, Mastodon, LinkedIn, YouTube 크기 프리셋이 있다. 모든 프리셋에서
  이미지 또는 비디오와 여러 캔버스를 선택할 수 있다. 원본 비율을 유지하며 지정 크기에
  남는 영역은 PNG에서 투명하고 MP4에서 검정이다. 프리셋은 플랫폼의 현재 업로드 수락을
  보증하지 않는다. 결과는 지정한 위치의 로컬 파일이며 외부 서비스로 전송하지 않는다.
- 앱과 CLI·MCP의 파일 출력은 프레임과 오디오를 일정 크기 단위로 처리해 조각화 MP4를
  임시 파일에 기록한 뒤 완성된 결과만 원자적으로 공개한다. 전체 프레임 수나 인코딩 결과
  바이트 수에 기존 4,096프레임·512 MiB 상한을 적용하지 않는다. 단일 프레임과 오디오
  블록의 작업 공간, 정수 표현, 코덱 및 저장 장치의 실제 한도는 적용된다. H.264 MP4의
  가로·세로는 각각 최소 16픽셀이면서 짝수여야 한다. 이에 필요한 `encode_sequence_stream`
  API가 포함된 iiVisualCodec Video 빌드가 필요하다. 메모리로 바이트 전체를 반환하는 기존
  `renderArtboardExports` API는 별도 예산을 유지한다.
- 편집기의 `Society draft`는 Society 초안 화면을 연다. 이 화면에서 현재 캔버스의
  프레임을 미리 보고 제목과 설명을 편집해 `.iisc`에 저장한다. 읽기 전용이면 편집과
  초안 저장을 막는다. 기존 문서에 남은 다른 플랫폼의 메타데이터는 삭제하지 않는다.
  환경설정의 Integration은 Society 연결 상태만 표시한다.
- Society Community에는 아직 연결 가능한 게시 서비스 계약이 없다. 따라서 출시 화면에
  게시 버튼을 표시하지 않고 미연결 상태를 알린다. 뷰모델의 게시 요청도 미지원 오류를
  반환한다. 실제 계정 연결·업로드·원격 게시·예약은 구현하거나 검증하지 않았으며,
  저장된 초안이 게시되었다는 뜻은 아니다. 서비스 구현 이후 명시적인 인증, 전송 결과와
  오류 계약이 필요하다.
- 이전 외부 발행 및 Buffer 서비스 소스와 검사는 기존 작업 보존을 위해 파일로 남지만
  앱의 활성 발행 빌드 경로와 해당 회귀 검사 등록에서 제외했다. 환경설정 뷰모델의 일부
  과거 설정 보조 코드는 남아 있으나 화면·공급자에 연결하지 않는다. 기존 보안 저장소
  자격과 공급자 동의는 자동 삭제하거나 철회하지 않는다. 사용자가 `--publishing-forget
  buffer` 등의 명령을 실행하면 해당 로컬 자격만 제거하며 공급자 측 철회는 별개이다.
- macOS arm64에서 `build/` 전체 컴파일과 자동 회귀 171개가 통과했다. 네이티브 창을
  실제로 여는 세 검사는 제외했다. 플랫폼 크기 및 원본 크기의 PNG 생성, Society 초안과
  읽기 전용 상태를 자동 검사했다. iiSDKBuilder의 앱 컴파일은 성공했으나 패키징은 서로
  다른 `libLVUINative.dylib` 사본의 충돌로 실패했다. 설치·배포, 실제 GUI와 Society 서비스
  게시, Windows·Linux는 검증하지 않았다. 당시에는 내보내기와 Society 초안 전용
  CLI·Python·MCP가 없었으며, 내보내기용 인터페이스의 이후 구현은 아래에 설명한다.
- 2026-12-13 macOS arm64 `build/` Release 전체 빌드와 창을 띄우지 않는 자동 회귀
  검사 170개가 통과했다. 출시 셸의 Society 초안 진입점, 게시 버튼 부재와 미연결 상태,
  이미지·비디오 생성 진입점을 검사했다. iiSDKBuilder 컴파일 전용 검증과 이후 관련
  검사 7개도 통과했다. 앱 창을 여는 세 검사와 시스템 클립보드를 쓰는 한 검사는
  제외했으며 실제 앱 조작, 모델 추론, Society 게시, 설치와 배포는 검증하지 않았다.
- 2026-12-13 캔버스 선택 순서와 개별 프레임, 문서 교체, PNG 및 오디오가 포함된 MP4를
  자동 검사했다. 1,920×1,080 크기 65프레임 비디오의 길이와 오디오 스트림도 확인했다.
  macOS arm64에서 iiSDKBuilder 컴파일 전용 빌드와 전체 빌드가 성공했고 Dreamscapes의
  창 없는 자동 검사 170개, iiVisualCodec 자동 검사 34개가 통과했다. 창을 여는 세 검사와
  시스템 클립보드 검사 하나는 제외했다. 실제 앱·GUI 실행, 설치, 배포 및 다른 운영체제는
  검증하지 않았다. 이 결과가 패키징이나 원격 게시의 성공을 뜻하지는 않는다.

### 내보내기 CLI·MCP·Python 연동

데스크톱 실행 파일의 `export`는 저장된 `.iisc`와 연결된 현재 에디터 문서를 지원한다.
세 인터페이스는 앱과 같은 내보내기 검증·렌더링·파일 저장 경로를 사용한다. 캔버스 ID는
먼저 문서를 조회해 얻고, 호출자가 전달한 순서대로 `01-`, `02-`부터 번호를 붙인다.
같은 캔버스의 중복 선택은 거부한다. 이미지는 각 캔버스에 1부터 시작하는 프레임을
지정해야 하며 프레임이 하나인 문서도 `1`을 지정한다. 비디오는 프레임 인자를 받지 않고
전체 타임라인과 활성 오디오를 내보낸다. 이미지·비디오와 플랫폼 크기 프리셋은 앱과
동일하다.

모든 입력·출력 경로는 절대 경로이며 `.`이나 `..` 없이 정규화해야 한다. 출력 디렉터리는
미리 존재해야 한다. 다음 예의 실행 파일, 파일 경로와 캔버스 ID는 실제 값으로 바꾼다.

```sh
APP="/absolute/path/to/Dreamscapes"
"$APP" export inspect --file "/absolute/work/document.iisc"
"$APP" export write --file "/absolute/work/document.iisc" \
  --destination "/absolute/output" --format image \
  --canvas "canvas-b" --frame 9 --canvas "canvas-a" --frame 2
"$APP" export write --file "/absolute/work/document.iisc" \
  --destination "/absolute/output" --format video \
  --canvas "canvas-b" --canvas "canvas-a"
```

`inspect` 결과의 `canvases`에는 ID·이름·크기, 최상위에는 `frame_count`와 프레임
속도가 있다. `--profile`은 생략하거나 `original`을 쓰면 원본 크기이다. 앱과 같은
`x`, `facebook`, `instagram`, `threads`, `pinterest`, `pixiv`, `artstation`,
`tumblr`, `mastodon`, `linkedin`, `youtube` ID도 사용할 수 있다. `export --help`에
전체 CLI 구문이 있다.

현재 에디터를 사용하려면 그 앱 프로세스를 명시적인 로컬 소켓으로 시작해야 한다.
이미 시작한 프로세스에 사후 활성화할 수는 없다. 소켓 경로의 부모 디렉터리는 미리
존재해야 하고 같은 경로에 다른 파일이 없어야 하며 운영체제의 로컬 소켓 경로 길이
제한을 따라야 한다. 32~256바이트의 예측하기 어려운 토큰을 앱과 호출 프로세스의
`DREAMSCAPES_EXPORT_AGENT_TOKEN` 환경 변수에 같은 값으로 전달한다. 토큰은 명령행
인자나 MCP 도구 인자에 넣지 않는다. 다음은 POSIX 셸의 예이며 앱이 준비된 뒤 조회한다.

```sh
export DREAMSCAPES_EXPORT_AGENT_TOKEN="$(openssl rand -hex 32)"
"$APP" --export-agent-listen "/absolute/private/editor.sock" &
"$APP" export inspect --current "/absolute/private/editor.sock"
"$APP" export write --current "/absolute/private/editor.sock" \
  --destination "/absolute/output" --format image --canvas "canvas-a" --frame 2
```

서로 다른 셸이나 다른 앱에서 호출할 때도 동일한 토큰을 해당 프로세스에 안전하게
전달해야 한다. POSIX 소켓에는 소유자 전용 권한이 적용된다. 현재 에디터가 없거나
토큰이 틀리면 오류가 반환된다. 요청 시점의 문서 스냅샷을 사용하므로 저장하지 않은
변경을 포함하며, 이후 다른 문서로 바뀌어도 해당 내보내기에는 영향을 주지 않는다.

MCP 클라이언트는 다음과 같이 `export mcp`를 표준 입출력 서버로 등록한다. 저장 파일만
쓰면 `env`를 생략할 수 있다. 현재 에디터를 쓸 때는 앱과 같은 비밀을 제공한다.

```json
{
  "mcpServers": {
    "dreamscapes-export": {
      "command": "/absolute/path/to/Dreamscapes",
      "args": ["export", "mcp"],
      "env": {"DREAMSCAPES_EXPORT_AGENT_TOKEN": "<same-secret-as-editor>"}
    }
  }
}
```

MCP 도구는 `dreamscapes_inspect_canvases`와 `dreamscapes_export_canvases`이다.
`tools/list`가 공개하는 스키마에 소스와 이미지 프레임의 필수 조건이 있다. 예를 들어
현재 에디터의 이미지를 내보내는 `dreamscapes_export_canvases` 인자는 다음과 같다.

```json
{
  "source": "current",
  "endpoint": "/absolute/private/editor.sock",
  "destination": "/absolute/output",
  "format": "image",
  "canvases": [{"id": "canvas-b", "frame": 9}, {"id": "canvas-a", "frame": 2}]
}
```

저장 파일은 `source`를 `file`로 바꾸고 `endpoint` 대신 `path`에 `.iisc` 절대 경로를
넣는다. 비디오는 `format`을 `video`로 바꾸고 각 캔버스의 `frame`을 생략한다. 성공 시
MCP의 `structuredContent`와 텍스트 결과에 `ok`와 파일 목록이 있다. 실패 시 `isError`가
참이고 텍스트 결과의 JSON에 오류와 이미 완성된 `files` 목록이 있다.

Python에서는 앱 번들의 macOS `Contents/Resources/Agent/` 또는 다른 데스크톱 빌드의
실행 파일 옆 `agent/`에 있는 `dreamscapes_export.py`를 가져온다. 다음 예의 실행 파일,
작업 디렉터리, 파일과 캔버스 ID를 실제 값으로 바꾼다.

```python
import os
from dreamscapes_export import ExportClient

client = ExportClient("/absolute/path/to/Dreamscapes",
                      working_directory="/absolute/work",
                      environment=os.environ.copy())
print(client.inspect(file="/absolute/work/document.iisc"))
result = client.export("/absolute/output", "image", [("canvas-b", 9), ("canvas-a", 2)],
                       file="/absolute/work/document.iisc")
```

현재 문서는 `file` 대신 `current_endpoint`를 지정한다. 비디오의 각 캔버스 프레임은
`None`이다. `mcp_configuration()`은 같은 실행 파일·환경·작업 디렉터리의 MCP 설정을
반환한다. `ExportError.files`에는 실패 전 완성된 파일이 담긴다. CLI는 성공 또는 실패를
JSON과 종료 코드로 반환하며, 입력 오류·인증 오류·인코더 오류를 성공으로 처리하지
않는다. 기존 파일은 덮어쓰지 않는다. 중간 실패나 연결 단절·시간 초과 후에는 일부
파일이 이미 기록되었을 수 있으므로 자동 재시도하지 않는다.

저장 파일의 쓰기는 새 라이선스 판정을 거치고, 현재 문서는 앱의 열람 전용 상태를 따른다.
읽기 전용으로 전환되면 대기 중인 작업을 취소한다. MCP와 소켓의 개별 메시지 한도는
1 MiB이고 현재 문서 연결은 최대 16개이다. 현재 문서 호출과 Python 클라이언트에는 기본
작업 시간 제한이 없으며 Python 호출자는 필요할 때 양의 유한 `timeout`을 지정할 수 있다.
외부 MCP 클라이언트가 자체 시간 제한을 적용할 수 있다. 데스크톱 빌드에는
iiAgentApplicationInterface 0.1 이상이 필요하다.

2026-12-13 macOS arm64에서 iiSDKBuilder 컴파일 전용 빌드와 `build/` 전체 Release
빌드가 성공했다. 창을 열거나 시스템 클립보드를 사용하는 네 검사를 제외한 자동 회귀
172개와 내보내기 집중 검사 9개가 통과했다. 저장 파일과 테스트용 미저장 스냅샷에 대해
캔버스 순서, 별도 이미지 프레임, MP4 오디오, MCP 스키마·호출, 토큰 인증과 열람 전용
상태를 검사했다. iiAgentApplicationInterface의 관련 자동 검사 2개도 통과했다. 실제 앱과
GUI, 외부 MCP 클라이언트, Windows·Linux, 패키징·설치·배포는 실행하거나 검증하지 않았다.

2026-12-13 macOS arm64에서 변경 후 iiSDKBuilder 앱 빌드와 `build/` 전체 빌드가
성공했다. 실제 창이나 시스템 클립보드를 사용하는 4개를 제외한 자동 회귀 172개와
열린 문서 상태의 홈 생성 추가 검사가 통과했다. 4,100프레임 MP4의 첫·마지막 프레임,
끝 구간 오디오의 시점, 기존 파일 보존을 검사했다. iiVisualCodec 자동 검사 34개와
iiLocalDiffusion의 영상 계획·런타임·라우팅·보간·네이티브 영상 관련 검사가 통과했다.
영상 런타임 검사는 첫 180초 실행이 시간 초과되어 600초 한도로 다시 실행해 통과했다.
이는 실제 앱, GUI, 모델 추론, 다른 운영체제, 패키징·설치·배포 또는 `.iisc` 지연 읽기
완료의 증거가 아니다.

---
수정: Codex (GPT-6) · 2026-12-11 12:27 KST · 열람 전용 권한 기반과 미연결된 라이선스 과제 기록
수정: Codex (GPT-6) · 2026-12-11 12:48 KST · 기존 라이선스 판정과 열람 전용 경로의 연결 및 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-11 12:50 KST · 독립 에이전트 명령의 권한 적용 범위 기록
수정: Codex (GPT-6) · 2026-12-11 21:10 KST · 생성 현황 화면의 실제 큐·미디어·문서 정보 연결과 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-11 22:27 KST · 정밀 에디터 복원 진행과 미구현·실행 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-11 23:17 KST · Preference 소셜 발행 연동과 플랫폼별 미완료 범위 기록
수정: Codex (GPT-6) · 2026-12-11 23:47 KST · 대상 선택과 기기별 동의·토큰 갱신, 게시 경로의 남은 제한 기록

수정: Codex (GPT-6) · 2026-12-12 00:15 KST · 사용자별 로컬 발행 권한, YouTube 정책과 미완료 범위 반영

수정: Codex (GPT-6) · 2026-12-12 01:23 KST · 플랫폼별 이용자 인증, 수동 게시와 검증 범위 반영

수정: Codex (GPT-6) · 2026-12-12 02:01 KST · 기기 OAuth 콜백과 수동 게시 원고 전달, 검증 범위 반영

수정: Codex (GPT-6) · 2026-12-12 02:27 KST · 플랫폼 연동과 발행 자격의 읽기 전용 확인 및 결과 표시 기록

수정: Codex (GPT-6) · 2026-12-12 08:33 KST · 발행 단계, Pin 선택과 미완성·검증 범위 기록
수정: Codex (GPT-6) · 2026-12-12 09:32 KST · Buffer 공개 클라이언트, 대기열 경로와 미배포·검증 제한 기록
수정: Codex (GPT-6) · 2026-12-12 09:45 KST · Buffer 스레드와 최신 빌드 제한 기록
수정: Codex (GPT-6) · 2026-12-12 10:14 KST · Dreamscapes 체험·만료 판정과 검증 범위 반영

수정: Codex (GPT-6) · 2026-12-12 10:40 KST · 플랫폼 로컬 내보내기, Society 초안 및 현재 검증 범위 기록

수정: Codex (GPT-6) · 2026-12-12 11:16 KST · 계정별 체험 이력 동기화와 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-13 18:21 KST · Society 초안 진입점과 미연결 게시 버튼 숨김 및 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-13 19:21 KST · 순서별 캔버스 내보내기, 개별 프레임 선택과 오디오 포함 비디오 계약 기록
수정: Codex (GPT-6) · 2026-12-13 20:27 KST · 저장 파일과 현재 에디터 내보내기 CLI·MCP·Python 계약 및 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-13 21:51 KST · 독립 생성, 긴 영상 스트리밍 출력과 미완료 저장·가져오기 범위 기록

수정: Codex (GPT-6) · 2026-12-14 01:24 KST · 긴 영상의 단일 파일 저장, 범위 읽기와 검증 결과 갱신

## 작성·변경 기록

- 변경: Codex | 2026-12-11T12:27:58+09:00 | 열람 전용 권한 경계, 취소 범위와 검증 결과 기록
- 변경: Codex | 2026-12-11T12:48:26+09:00 | 검증 ON 판정의 열람 전용 연결, 후속 상태 반영과 양쪽 빌드 검증 기록
- 변경: Codex | 2026-12-11T12:50:46+09:00 | 셸 초기화 전 에이전트 명령의 권한 공백 명시
- 변경: Codex | 2026-12-11T21:10:53+09:00 | 생성 현황 화면과 문서 메타데이터, 사용 가능한 SDK 범위 및 회귀 검사 기록
- 변경: Codex | 2026-12-11T22:27:15+09:00 | 정밀 에디터 연결, 벡터 편집과 지우개·자동 보정, 남은 도구 및 검증 결과 기록
- 변경: Codex | 2026-12-11T23:17:00+09:00 | Integration 화면, 기기별 계정 권한 전달, 제한과 자동 검사 결과 기록
- 변경: Codex | 2026-12-11T23:47:48+09:00 | 9개 플랫폼 계정 연결, 사용자 확인, 갱신 및 검증 범위 갱신
- 변경: Codex | 2026-12-12T00:15:20+09:00 | 사용자별 로컬 발행 권한, YouTube 정책과 미완료 범위 반영
- 변경: Codex | 2026-12-12T01:23:48+09:00 | 이용자별 인증, 수동 게시 및 검증 범위 갱신
- 변경: Codex | 2026-12-12T02:01:47+09:00 | 기기 콜백과 게시 원고 전달 절차 및 검증 결과 갱신
- 변경: Codex | 2026-12-12T02:27:56+09:00 | 읽기 전용 연동 검증, 발행 권한의 한계 및 회귀 검사 결과 기록
- 변경: Codex | 2026-12-12T08:33:29+09:00 | Figma 발행 단계, 이용자별 계정 안내, 선택 전송과 검증 범위 기록
- 변경: Codex | 2026-12-12T09:32:05+09:00 | Buffer 연동, 비활성 출시 조건과 검증 결과 기록
- 변경: Codex | 2026-12-12T09:45:13+09:00 | Buffer 스레드와 집중 검사 및 전체 빌드 장애 기록
- 변경: Codex | 2026-12-12T10:14:50+09:00 | Dreamscapes 체험·만료 판정과 검증 범위 반영
- 변경: Codex | 2026-12-12T10:40:58+09:00 | 플랫폼 로컬 내보내기, Society 초안 및 현재 검증 범위 기록
- 변경: Codex | 2026-12-12T11:16:41+09:00 | 계정별 체험 이력 동기화와 검증 범위 반영
- 변경: Codex | 2026-12-13T18:21:01+09:00 | Society 초안 표시, 미연결 게시 버튼 숨김과 Release 회귀 검사 기록
- 변경: Codex | 2026-12-13T19:21:11+09:00 | 캔버스별 프레임과 선택 순서, 순차 비디오 인코딩 및 검증 범위 기록
- 변경: Codex | 2026-12-13T20:27:09+09:00 | 내보내기 CLI·MCP·Python 사용법, 현재 문서 연결 및 회귀 검사 기록
- 변경: Codex | 2026-12-13T21:51:32+09:00 | 독립 생성과 순차 영상 출력의 검증 결과 및 `.iisc` 지연 읽기 미완료 범위 기록
- 변경: Codex | 2026-12-14T01:24:50+09:00 | 긴 영상의 단일 파일 저장, 범위 읽기와 검증 결과 갱신
