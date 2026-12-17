# Raw IQ sidecar v1: recording layout

- Design: Accepted
- Implementation: Implemented
- Verification: Partial

ADR-024/033/034/035/040. First increment: schema for the recording section,
Qt-free types and validation. Second increment: the Qt application-layer
JSON codec. Third increment: read-only file preflight. Fourth increment:
session-owned metadata store and atomic save. GUI integration follows.

## Document envelope

The file next to `recording.raw` is `recording.raw.iqscope.json` (append the
suffix, do not replace the raw extension). UTF-8 JSON, top-level object.
`schema_version` is the integer 1. `recording` is required. `view` is an
object; `markers` and `annotations` are arrays. The latter three sections
may be omitted on input, defaulting to empty values; their typed fields will
be defined with Coordinates and ViewState. An implementation must preserve
unrecognized fields and sections when editing a known version, including
nested fields of surviving records. An unsupported version, invalid recording
section or malformed document must not be silently overwritten. A caller
can offer explicit manual recovery or analysis without saving. Invalid view
state must be reported separately and must not invalidate known recording facts.

Example (the second segment follows a loss of unknown length):

```json
{
  "schema_version": 1,
  "recording": {
    "sample_count": "10000000",
    "segments": [
      {
        "id": "1",
        "first_sample": "0",
        "end_sample": "5000000",
        "sample_format": "CF32_LE",
        "sample_rate_hz": 2500000,
        "center_frequency_hz": 469400000,
        "relative_start_ns": "0"
      },
      {
        "id": "2",
        "first_sample": "5000000",
        "end_sample": "10000000",
        "sample_format": "CF32_LE",
        "sample_rate_hz": 2500000,
        "center_frequency_hz": 469400000,
        "relative_start_ns": null
      }
    ],
    "gaps": [
      {
        "before_segment_id": "2",
        "lost_samples": null,
        "duration_ns": null
      }
    ]
  },
  "view": {},
  "markers": [],
  "annotations": []
}
```

## Recording section rules

All fields shown in `recording` are required for v1. Explicit JSON null is
allowed only for the nullable fields below. The codec checks the JSON type before decoding; numbers are not coerced
to strings or vice versa. Duplicate object keys are invalid at any nesting
level. The codec validates syntax with Qt, then scans the original JSON for
object keys (decoding escaped names with Qt) before accepting the document,
because Qt JSON object parsing alone may collapse keys. No implicit timezone or UTC is derived from a GQRX filename.

| Field | Type and semantics |
| --- | --- |
| `sample_count` | uint64 decimal string; count of complete stored complex samples |
| `segments[].id` | uint64 decimal string; unique within this recording |
| `first_sample`, `end_sample` | uint64 decimal strings; half-open range in the raw file |
| `sample_format` | string `CF32_LE` for v1 |
| `sample_rate_hz` | finite positive JSON number, double |
| `center_frequency_hz` | finite JSON number, double, or null |
| `relative_start_ns` | int64 decimal string, or null (unknown relative start) |
| `gaps[].before_segment_id` | uint64 decimal string; ID of the segment after a gap |
| `lost_samples`, `duration_ns` | uint64 decimal strings, or null (unknown) |

Use decimal strings for all 64-bit integer fields, including future sample
indices and nanosecond marker coordinates, not JSON doubles. Canonical decimal
is `0` or nonzero digits without a leading zero; signed fields additionally
allow a leading minus (not `-0`). No whitespace, plus, exponent or fractional
part. Reject overflow; do not round or clamp. `parseSidecarUnsigned` and
`parseSidecarSigned` implement this rule using `from_chars`. Encoding uses
`std::to_string` on the corresponding integer type.

Segment ranges cover `[0,sample_count)` exactly, in order, without overlap
or holes. A nonempty file has nonempty segments; an empty file has exactly
one empty segment with metadata, as in `RawIqFile`. Gap records are ordered
by segment position (not by numerical ID), unique, and reference internal
boundaries only. A change of metadata may introduce a segment without a gap.
A gap is a discontinuity in the signal, not extra samples in the raw file;
unknown loss or duration stays null and is not zero. No duration is inferred
from loss count across changes of rate. A known zero is distinct from null.
Leading/trailing loss, hardware gain/filter metadata, UTC and active Recorder
checkpoint fields are not modeled in this first Viewer layout; preserve
unknown extension fields. The time model and cross-segment timestamp
consistency checks belong to the Coordinates increment.

`SidecarRecording` reuses `SignalSegment` and `RecordingMetadata`. In this
**offline stored layout** sample indices are physical complex-sample offsets;
this is not a requirement for `IIqDataSource` live snapshots. Validation checks
coverage, unique IDs, supported format, finite parameters and gap references,
without adding counts or multiplying by bytes per sample. It does not assert
that a physical file of the declared size exists. Before opening a sidecar-backed
recording the loader must compare the declared count with actual complete
samples (and report trailing bytes). A mismatch must be explicit, not treated
as verified metadata for an unknown tail. The current raw reader still exposes
one confirmed homogeneous segment, not a sidecar-driven segmented reader.

## JSON codec

`src/app/SidecarCodec` uses Qt Core only in the application layer. The codec
accepts and returns JSON bytes, not file paths. `decodeSidecar` returns a typed
`SidecarDocument` or `SidecarError` (malformed JSON, duplicate key, unsupported
version, invalid recording). Missing view sections are defaulted. Wrong section
types set `invalidViewState`; recording facts remain usable and invalid view
values are retained rather than erased. `encodeSidecar` validates recording
again, updates known fields in the preserved envelope, and matches existing
segments/gaps by stable ID to keep their extension fields. Deleted records
and their extensions are removed; new records do not inherit extensions by
array position. Unknown JSON values are preserved at Qt JSON value semantics,
not byte-for-byte formatting, object key order or arbitrary-precision numeric
lexemes. Future exact integer fields must also use decimal strings.

The codec is not a file loader or a recovery policy. An unsupported, malformed
or invalid recording must not be replaced automatically; the store is
responsible for refusing writes after such a load failure, using the file preflight, and preventing concurrent section writers. The eight
codec tests are part of the GUI-enabled GCC/Clang test target (Qt Core, no
window). Existing ASan/UBSan and TSan presets still test Qt-free core only.

## Read-only file preflight

`SidecarFile` appends `.iqscope.json` to the raw path, inspects the raw file
size without reading IQ data, reads the metadata file and delegates to the
codec. It rejects a sample-count mismatch in either direction and returns
`rawFileBytes` and `trailingBytes` for successful loads. The raw reader must
still compare its own opened-file size against the preflight result; this
is not an identity guarantee against external replacement of a path.
The offline immutable-file contract remains in effect.

Absent raw file, missing sidecar, unreadable/non-regular sidecar, oversize
sidecar and count mismatch have distinct file-level errors; codec errors
remain distinct. Sidecar symlinks are refused (including dangling symlinks)
to avoid ambiguous save ownership. A missing result from the read-only
preflight is not authorization to create a file; the writer must
recheck the destination and refuse implicit overwrite after any error.
Metadata reading is capped at 16 MiB, with a second bound on the actual
read to handle unexpected growth; this is a configurable-in-code v1
resource limit, not a limit on the size of IQ data. Writing respects
the same limit. The loader never writes either file. The eight
additional GoogleTests cover path derivation, exact and partial-sample
sizes, empty and 40 GiB sparse recordings, mismatch, missing/damaged/
unsupported sidecar, directory/symlink and the metadata read limit.

## Session-owned metadata store

`RecordingMetadataStore` is a noncopyable app-layer owner for one offline
session. Callers serialize its operations on the session owner thread; it
is not a concurrent multi-writer API. No destructor write. `load` accepts a
validated existing file; `initializeNew` is explicit and only accepts a
missing sidecar with a valid recording matching the current IQ sample count.
Malformed, unsupported, oversized and mismatched files cannot be implicitly
replaced. The path is made absolute at construction. The store exposes value
snapshots and dirty state; updates to recording, view and collections are
separate. View patches replace only supplied top-level keys; an invalid view
is not implicitly replaced. Markers/annotations can be explicitly replaced as
whole collections; typed item edits and nested view updates will be defined
with Coordinates and ViewState. Untouched sections and recording extensions
survive saves. The recording model is authoritative; `original` is the
preserved JSON envelope, not a second editable recording model.

`save` validates/encodes the current document, bounds the serialized bytes,
re-decodes to refresh the persisted envelope, and checks raw size and exact
previous sidecar bytes (or continued absence for new metadata) before
publishing. A changed destination or raw size refuses the save. QSaveFile
writes a temporary file in the same directory and commits atomically with
`setDirectWriteFallback(false)`. Failure leaves dirty state for retry; no
alternate destination or non-atomic fallback. A clean save is a no-op.
This is a best-effort external-change check, not an atomic compare-and-swap
or cross-process lock. The single-writer and immutable raw-file assumptions
remain necessary; no power-loss durability guarantee is made.

Nine store tests exercise explicit creation, repeat save, independent
section updates, preserved extensions, malformed/unsupported files, changed
or removed destinations, raw-size changes, invalid recording and view,
size limits, and atomic write refusal/retry (permission test can skip under
privileged credentials). GUI-enabled GCC/Clang CI is required; locally Qt
SDK is unavailable. The new Qt code is not yet verified by compilation.

## Next increments

- Attach store to RecordingSession and implement serialized, debounced GUI
  autosave (500 ms), error presentation, and explicit recovery policies.
- Typed view/markers when coordinate and view contracts are implemented.
  Active Recorder durability/recovery remains second queue.
