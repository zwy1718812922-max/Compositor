# Cloud image processing

The right sidebar's **AI 图像处理** panel uses a single vertical column. Open it from **窗口 → AI 图像处理**. Its settings button opens **首选项 → AI 服务**, also available through Ctrl+K.

## Current implementation (0.18.29)

- Text generation sends only the prompt. Current-layer editing sends the selected raster layer's unscaled PNG pixels with padding to match the requested output ratio. Local retouching sends only the selected area with a small context border and a separate grayscale selection guide. Neither mode uploads other layers, the project, or attachments. The panel names the upload scope before submission. Hidden, locked, multiple, and non-raster targets are rejected.
- Ark defaults to `doubao-seedream-5-0-260128`; Tencent TokenHub defaults to `hy-image-v3.5-preview` and also supports `hy-image-v3`; OpenAI defaults to `gpt-image-2`. Endpoint and custom model IDs are configurable in preferences. The panel offers Image 2, Image 2.5 Sunburst/Flare, and Image 2.6 Sunburst/Flare; selection persists without changing the credential endpoint. Image 2 has low/medium/high/auto quality; 2.5 and 2.6 also expose xhigh/max. Only 2.6 sends low/medium/high complexity. Default quality is high and default 2.6 complexity is medium. Unsupported controls are hidden, and each model remembers its options separately. Supported OpenAI models also expose automatic, transparent PNG, and opaque backgrounds. Requests explicitly use PNG without lossy compression; transparent output sends the background parameter plus a short transparency instruction. Image 2 transparency is labeled as a preview capability. Ark/Hunyuan do not expose an unverified transparency option. Existing alpha and partially transparent edges are retained during decoding, layer insertion, edit alignment, and PNG export; local edits still affect only the selection. Providers have separate request adapters; Tencent uses its documented synchronous v3/v3.5 endpoints.
- Each click requests one image. There is no automatic billable retry or fallback to another provider. Connection checking only reads `/models`; a successful check does not guarantee model permission or generation credit. A provider without this listing endpoint cannot be verified by that check.
- A successful result creates a raster layer immediately, with no preview confirmation. Editing preserves the source layer and hides it in the same undo step. For edits, the result is mapped back from the padded reference coordinate grid into the original pixel dimensions. Only generated pixels are resampled; the original image is not downsampled. Layer position, scale, rotation, skew, and flips are retained exactly. Unexpected output ratios are rejected instead of shrinking or stretching the original layer. Local retouching blends generated pixels through the captured selection alpha, preserving every unselected source byte and the existing feathering. Existing source mask and layer styling remain on the replacement layer.
- A task remains bound to the originating document. If that document changes visually, the edit result is added hidden and marked “基于先前版本”. If it closes, the result can be opened as a new document. Active canvas/text operations finish before insertion. Cancellation ignores late results, creates no undo entry, and cannot promise that the provider stopped billing.
- Input including ratio padding is limited to 16,777,216 pixels, with an 8 MiB combined PNG budget for the reference and optional selection guide, without silent downsampling. The default aspect follows the full layer, local selection plus context, or canvas for text generation. The resolution control chooses automatic native size or an approximate long edge; a bounded size planner finds valid dimensions, prioritizing aspect ratio. OpenAI uses 16-pixel multiples with a 3:1 maximum ratio and a conservative 655,360–8,294,400 pixel / 3840-edge range. Other providers use their own bounded ranges. The panel displays the actual submitted dimensions and flags required padding or high-resolution cost. Only minimal integer-pixel padding is added instead of scaling the reference up to an exact rational multiple. In edit modes these controls never change the layer's displayed size. Output is capped at 16,777,216 pixels and 32 MiB encoded. Network response bytes, timeouts, and image formats are bounded. Tasks run as a three-stage pipeline: reference preparation/encoding runs on the Scheduler with a bounded source budget and releases it before HTTP begins; the HTTP request and CDN image download run on a dedicated off-Scheduler worker thread reserving 0 bytes of Scheduler budget so canvas filters, previews, and saves never stall; response decoding and tiling run back on the Scheduler with a bounded decode budget before canvas insertion on the UI thread.
- The panel exposes text generation, whole-layer editing, and local retouching. Local retouching requires a rectangular/lasso or other existing pixel selection; it returns a complete new layer immediately. Canvas expansion is not yet implemented.

## Credentials and transport

Windows Credential Manager stores keys, scoped by settings profile, provider, and canonical endpoint. QSettings stores only provider, endpoint, and model. Changing hosts cannot reuse the old host's saved key. Keys are never embedded in a project or release package. Preference changes apply on confirmation; blank key fields retain the credential for that exact endpoint. Removing a key is explicit.

Production endpoints and returned image URLs require HTTPS. Redirects are refused. CDN image downloads carry no API authorization header. Error messages do not echo response bodies, prompts, keys, or image data. There is no automatic upload or generation on startup. The local mock transport permits loopback HTTP only through an explicit test argument that is never exposed in preferences.

## Verification

`cloud_ai_tests` exercises adapter payloads, local HTTP responses, authorization separation on CDN requests, refused redirects, cancellation, no retry after 429, output decoding, document binding, result recovery after closing a document, undo, stale-result visibility, vertical layout, and dock integration. Tests use synthetic images and an injected mock key. They do not call paid image APIs or use personal artwork.

Official contracts used for implementation:

- [Ark image generation](https://console.volcengine.com/ark/region:cn-beijing/docs/image-generation-api)
- [Tencent Hunyuan image API](https://cloud.tencent.cn/document/product/1823/135745)
- [OpenAI image edits](https://developers.openai.com/api/reference/resources/images/methods/edit)

Live generation acceptance still requires a separately budgeted real request for each provider; mock success is not proof of account permissions, quota, or current service availability.


### Ark Lite configuration and service errors

For Seedream 5.0 Lite, both `doubao-seedream-5-0-260128` and the explicit Lite alias are documented. The adapter requests PNG and explicitly disables image sets. PNG output does not enable a transparent background: the documented Ark transparency parameter is limited to Pro/Flash under their specific image-input requirements. Lite does not expose that option here.

The documented Lite output range is 3,686,400–16,777,216 pixels, aspect ratio 1:16–16:1. A 1920-square output satisfies the lower bound, so the reported HTTP 400 cannot be diagnosed from size alone. The size planner prefers the conventional 2048-square budget for small requested sizes while keeping the documented validity limits. The Lite panel removes misleading sub-2K long-edge choices.

HTTP failures retain a safe status/code summary. A bounded, credential/prompt-redacted provider explanation is delivered only in memory to the requesting panel, not through scheduler diagnostic logging. Failed requests are not automatically repeated. The previously reported 400 root cause remains unverified until a new provider explanation is available.


### Layer placement (0.18.29)

All AI results insert immediately above the layer selected when the task started, in that layer's current group. Text generation uses the captured snapshot active ID without uploading that layer or hiding it. Whole/local edits use their source ID and retain the existing hide-original / stale-hidden-result behavior. Selecting another layer while waiting does not change placement. If the anchor was deleted, the generated pixels remain available through the existing open-as-new-project action instead of being inserted at an unrelated location. Insertion and visibility changes stay in a single undo entry.
