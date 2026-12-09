# Raw IQ sidecar v1: recording layout

ADR-024/033/034/035/040. First increment: schema for the recording section,
Qt-free types and validation. JSON I/O, session ownership and atomic save
are subsequent increments, not implemented by this contract alone.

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
allowed only for the nullable fields below. The future codec must check the
JSON type before decoding; numbers must not be coerced to strings or vice
versa. Duplicate object keys are invalid by schema; loader enforcement of
this rule is a remaining task (Qt JSON object parsing alone may collapse
keys). No implicit timezone or UTC is derived from a GQRX filename.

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

## Next increments

- JSON codec in the Qt application layer (Qt-free core remains independent),
  strict type/version validation, unknown-field preservation, read errors.
- Session-owned metadata store: section-specific updates and atomic QSaveFile
  commit with direct-write fallback disabled, then debounced GUI integration.
- Tests of real JSON round trips, unsupported versions, damaged metadata,
  read-only directories, preservation of sections and unchanged raw IQ.
- Typed view/markers when coordinate and view contracts are implemented.
  Active Recorder durability/recovery remains second queue.
