# Per-pixel color filters (grayscale, threshold, contrast, sepia, vignette) on 8-bit RGB in plain C++

Context: image is `std::vector<Pixel>` with `struct Pixel { unsigned char r,g,b; }`, row-major, `index = y*w + x`. Project has `clamp(low, high, v)`. Target functions: `applyGrayscale` (improve from `(r+g+b)/3`), `applyThreshold(p,t)`, `applyContrast(p,amt)`, `applySepia(p)`, `applyVignette(p,w,h,strength)`.

## Q1. Luminance-weighted grayscale (Rec.601 vs Rec.709, why green, gamma caveat, integer approximations)

### Takeaway
Replace `(r+g+b)/3` with a weighted sum, either Rec.601 luma `0.299R + 0.587G + 0.114B` or Rec.709/sRGB `0.2126R + 0.7152G + 0.0722B`. Green gets the largest weight because human vision is most sensitive to green. Applying these weights straight to 8-bit values gives *luma*, not true luminance. Simple tools accept that. The "correct" route linearizes sRGB first. The integer form `(77r + 150g + 29b) >> 8` is the standard fast Rec.601 approximation.

### Cited Findings
- Rec.601 (SD video) luma: Y' = 0.299R' + 0.587G' + 0.114B'. Rec.709 (HDTV) luma: Y' = 0.2126R' + 0.7152G' + 0.0722B'. Rec.2100 (HDR): 0.2627 / 0.6780 / 0.0593. — [Wikipedia: Grayscale](https://en.wikipedia.org/wiki/Grayscale); [Wikipedia: Luma (video)](https://en.wikipedia.org/wiki/Luma_(video))
- Why green weighs most: "Human vision is most sensitive to green, so this has the greatest coefficient value (0.7152)". Blue gets the smallest weight because vision is least sensitive to blue. — [Wikipedia: Grayscale](https://en.wikipedia.org/wiki/Grayscale)
- Luma vs luminance: "Luma is the weighted sum of gamma-compressed R′G′B′ components." Relative luminance is a weighted sum of *linear* RGB. So "luma does not exactly represent the luminance in an image." SMPTE EG 28 uses Y′ for luma and Y for luminance. — [Wikipedia: Luma (video)](https://en.wikipedia.org/wiki/Luma_(video))
- Why the 601 and 709 coefficients differ: Rec.709 was changed to give "theoretically correct" coefficients for its standard primary chromaticities, and that decision has been somewhat controversial. Its coefficients match the sRGB relative-luminance coefficients but are applied to gamma-compressed values. — [Wikipedia: Luma (video)](https://en.wikipedia.org/wiki/Luma_(video))
- The "correct" colorimetric route for sRGB has three steps, with channel values scaled to 0..1:
  1. Linearize each channel: C_lin = C/12.92 if C ≤ 0.04045, else ((C+0.055)/1.055)^2.4.
  2. Weight: Y_lin = 0.2126R_lin + 0.7152G_lin + 0.0722B_lin.
  3. Re-encode: Y = 12.92·Y_lin if Y_lin ≤ 0.0031308, else 1.055·Y_lin^(1/2.4) − 0.055.

  Then set R = G = B = Y. — [Wikipedia: Grayscale](https://en.wikipedia.org/wiki/Grayscale)
- The W3C CSS `grayscale(1)` filter uses the 0.2126 / 0.7152 / 0.0722 weights directly on the (non-linearized) channel values in a color matrix. A real-world tool therefore skips linearization. — [W3C Filter Effects Module Level 1](https://www.w3.org/TR/filter-effects-1/)
- Intel IPP's RGBToGray uses Y' = 0.299R' + 0.587G' + 0.114B'. — [Intel IPP RGBToGray](https://www.intel.com/content/www/us/en/docs/ipp/developer-guide-reference/2026-1/rgbtogray.html)
- Integer approximation: Y = 77R + 150G + 29B, then `>> 8` (divide by 256). It appears in MRPT's C++ image code. Adding +128 before the shift rounds instead of truncating. A Rec.709 variant is `(54r + 183g + 18b) >> 8`. Songho notes that integer multiplication is much faster than float. — [MRPT CImage_SSE3](https://docs.mrpt.org/reference/1.5.5/_c_image___s_s_e3_8cpp_source.html); [Processing forum](https://discourse.processing.org/t/color-to-grayscale-algorithm/45171/14); [songho.ca luminance](https://www.songho.ca/dsp/luminance/luminance.html)

### Inferences
- Check: 77 + 150 + 29 = 256, so pure white (255,255,255) maps to (256·255) >> 8 = 255 exactly, and the result can never exceed 255. No clamp is needed for the integer version. For 54 + 183 + 18 = 255, white maps to 254 without rounding, so use +128 rounding or float.
- Overflow note: with `unsigned char` inputs, the expression `77*p.r` is promoted to `int` in C++, so the sum (max 65,280) fits easily. Beginners should still store the result in an `int` before shifting and casting back.
- Float version: `0.299f*r + 0.587f*g + 0.114f*b`, then add 0.5f and cast (or use `std::lround`) for rounding. The maximum is 255.0, so the cast is safe.
- Step-by-step for the learner: for each pixel, compute Y from the original r,g,b, then write Y into all three channels.
- The plain average gives blue as much weight as green. As a result, a pure blue (0,0,255) and a pure green (0,255,0) become the same gray (85), even though green looks much brighter.

### Gaps
- I did not fetch the ITU-R BT.601/BT.709 PDFs directly. The coefficients are cited through Wikipedia and Intel IPP.
- Szeliski chapter 3.1 was not fetched.

## Q2. Threshold (basic, per-channel variant, Otsu)

### Takeaway
Threshold means: compute luminance, then output pure black (0,0,0) if it is below t, else pure white (255,255,255). Variants include per-channel thresholds and automatic t via Otsu's method. Otsu builds a 256-bin histogram and picks the t that maximizes the between-class variance.

### Cited Findings
- Simple thresholding replaces "each pixel in an image with a black pixel if the image intensity" is below T, and with white otherwise. — [Wikipedia: Thresholding](https://en.wikipedia.org/wiki/Thresholding_(image_processing))
- Color variant: use "a separate threshold for each of the RGB components of the image" and combine with logical AND. HSL/HSV are often preferred, and hue needs circular thresholding. — [Wikipedia: Thresholding](https://en.wikipedia.org/wiki/Thresholding_(image_processing))
- Automatic method families (Sezgin 2004): histogram-shape, clustering (Otsu), entropy, object-attribute and spatial. Adaptive/local thresholding (Niblack, Bernsen, Sauvola) varies T by neighborhood for uneven lighting. — [Wikipedia: Thresholding](https://en.wikipedia.org/wiki/Thresholding_(image_processing))
- Otsu steps:
  1. Build a normalized histogram P(i).
  2. For each t, split pixels into C0 (levels below t) and C1 (levels t and up).
  3. Compute class weights ω0, ω1 (cumulative probabilities) and class means μ0, μ1.
  4. Compute the between-class variance σb² = ω0·ω1·(μ0 − μ1)².
  5. Pick the t that maximizes σb².

  Running sums let the search be a single pass over the histogram. — [Wikipedia: Otsu's method](https://en.wikipedia.org/wiki/Otsu%27s_method)
- A threshold is also expressible as a 256-entry LUT. NI's example sets values below 49 to 0 and values above 191 to 255. — [NI Vision: Lookup tables](https://www.ni.com/docs/en-US/bundle/ni-vision/page/lookup-tables.html)

### Inferences
- Decide explicitly whether the comparison is `<` or `<=`. The Wikipedia definition is "less than T → black". Document the choice so `t = 128` behaves predictably.
- Reuse the improved grayscale (luma) helper inside threshold, rather than duplicating the formula.
- For beginner Otsu: use an `int hist[256]` counting loop, then loop t over 0..255 with running `sumB`, `wB` and the total sum. Use `double` for the variance to avoid overflow, since counts × levels² can exceed 32-bit int on large images.
- Validate t: clamp it to 0..255, or note that t ≤ 0 gives an all-white image and t > 255 gives all black.

### Gaps
- Otsu's original 1979 paper was not fetched. The description relies on Wikipedia.

## Q3. Contrast with a parameter (and brightness)

### Takeaway
Contrast scales each channel's distance from mid-gray: `out = F·(v − 128) + 128`, then clamp to 0..255. The widely copied mapping from a slider C in [−255, 255] to F is `F = 259·(C + 255) / (255·(259 − C))`, from the dfstudios "Image Processing Algorithms Part 5: Contrast Adjustment" article. Its author says the 259 is a rounded constant and that he can't recall where the formula came from. Brightness is additive: `out = v + b`, clamped. CSS defines contrast as a linear slope around 0.5 and brightness as a multiplier.

### Cited Findings
- dfstudios formula: `factor = (259 * (contrast + 255)) / (255 * (259 - contrast))`, with contrast in −255..+255. Each channel becomes `Truncate(factor * (Red - 128) + 128)`, and likewise for G and B. Truncate() keeps values in 0..255. The factor must be floating point. — [dfstudios: Image Processing Algorithms Part 5](https://www.dfstudios.co.uk/articles/programming/image-programming-algorithms/image-processing-algorithms-part-5-contrast-adjustment/)
- Origin of 259: in the article comments the author says 259 "has been rounded for simplicity". He gives ~259.0476 as the value that keeps the factor range nearer 0..128, says 259 yields a range of 0 to 129.5, and says he could not find where he originally got the formula (it may be his own or from a book or site). — [dfstudios (comments)](https://www.dfstudios.co.uk/articles/programming/image-programming-algorithms/image-processing-algorithms-part-5-contrast-adjustment/)
- W3C CSS `contrast(amount)`: linear transfer with slope = amount and intercept = −(0.5·amount) + 0.5, on 0..1 values. That is the same "scale around midpoint" idea, and amount = 0 gives solid gray. `brightness(amount)`: slope = amount (a multiplier, no intercept). — [W3C Filter Effects Module Level 1](https://www.w3.org/TR/filter-effects-1/)
- A 256-entry table can change the brightness and contrast of an image by reshaping the response curve. — [Apple Accelerate applyLookup](https://developer.apple.com/documentation/accelerate/vimage/pixelbuffer/applylookup(_:destination:)-5r7bq.md)

### Inferences
- Sanity checks on the dfstudios F: C = 0 gives F = 259·255/(255·259) = 1 (no change). C = 255 gives a denominator of 255·4, so F = 259·510/1020 ≈ 129.5 (near-threshold look). C = −255 gives F = 0 (all pixels become 128, flat gray). C = 259 would divide by zero, so restrict C to ≤ 255.
- A simpler API for beginners: let `amt` be the factor F directly (1.0 = unchanged, >1 more contrast, 0..1 less contrast). This mirrors CSS `contrast()`.
- Clamping is mandatory because F·(v−128) can be far outside ±128. Do the math in `float` or `int`, clamp, and only then cast to `unsigned char`. Casting first wraps around (e.g. 300 → 44).
- Using 128 vs 127.5 as the midpoint is a minor choice, and dfstudios uses 128.
- Brightness: additive (`v + b`) shifts all values. Multiplicative (`v * k`, as in CSS) scales toward black. Both need clamping.

### Gaps
- No primary academic origin for the 259 formula was found. Even its popularizer cannot source it.

## Q4. Sepia matrix

### Takeaway
The standard sepia matrix is R' = .393R + .769G + .189B, G' = .349R + .686G + .168B, B' = .272R + .534G + .131B. Its most authoritative published home is the W3C Filter Effects spec (CSS `sepia(1)`). The popular "recommended by Microsoft" attribution is only a forum claim. Rows sum to more than 1, so results must be clamped. All three outputs must be computed from the original r,g,b before writing any of them back.

### Cited Findings
- W3C `sepia(amount)` equivalent feColorMatrix at amount = 1 gives exactly rows (0.393, 0.769, 0.189), (0.349, 0.686, 0.168), (0.272, 0.534, 0.131). For partial amounts each coefficient is interpolated toward identity, e.g. R-row = (0.393 + 0.607·[1−amount], 0.769 − 0.769·[1−amount], 0.189 − 0.189·[1−amount]). — [W3C Filter Effects Module Level 1](https://www.w3.org/TR/filter-effects-1/)
- The W3C grayscale(amount) matrix uses the same interpolation pattern with 0.2126 / 0.7152 / 0.0722. — [W3C Filter Effects Module Level 1](https://www.w3.org/TR/filter-effects-1/)
- Microsoft attribution: a NES-dev forum thread states these are the sepia values "recommended by Microsoft", and a reply disputes it. A university-hosted JS demo (Pixastic) labels them "// Microsoft". Microsoft's .NET has a `SepiaEffect` class (ColorMatrixEffect), but its docs snippet doesn't show coefficients. — [nesdev forum](https://nesdev.nes.science/f21/t13332.xhtml); [Pixastic sepia (math.vu.nl)](https://math.vu.nl/~eliens/demo/graphic-canvas-util-pixastic-actions-sepia.js.html); [Microsoft Learn: SepiaEffect](https://learn.microsoft.com/en-gb/dotnet/api/system.drawing.imaging.effects.sepiaeffect?view=net-9.0)
- The same matrix is used by Albumentations' ToSepia transform. — [Albumentations ToSepia](https://albumentations.ai/explore/transform/ToSepia/docs/)

### Inferences
- Row sums are 1.351, 1.203 and 0.937. For white (255,255,255) that gives R' ≈ 344 and G' ≈ 307, which overflow, while B' ≈ 239. Clamping to 255 is therefore required for R and G. B can never exceed 255, but clamping all three is simpler and safe.
- The red row sums highest and the blue row lowest, which is what tints the image warm brown.
- Order-of-operations bug to warn about: if you write `p.r = ...` and then compute `p.g` using the new `p.r`, the result is wrong. Copy r,g,b into local `int`/`float` variables first, compute all three, clamp, then assign.
- An optional "intensity" parameter can lerp between the original and sepia: `out = orig + amount·(sepia − orig)`. This is equivalent to the W3C amount interpolation.
- Use float math. An integer version is possible with coefficients ×1024 and `>> 10`, but it is unnecessary for a beginner.

### Gaps
- I could not confirm a primary Microsoft document that originated the coefficients. The .NET source page returned 404. Treat "Microsoft origin" as folklore and cite W3C instead.

## Q5. Vignette

### Takeaway
For each pixel, compute its distance from the image center and normalize it to 0..1. Use the corner distance, or divide dx by w/2 and dy by h/2 for an elliptical vignette on non-square images. Map that through a falloff curve (linear, quadratic, smoothstep, or physically inspired cos⁴) to a darkening factor in [0,1] scaled by `strength`, then multiply every channel by the factor. Real lenses fall off by the "cosine fourth" law.

### Cited Findings
- Natural vignetting: "The falloff is approximated by the cos4 or "cosine fourth" law of illumination fall off." Illumination is ~87% of center at a 15° chief-ray angle and ~56% at 30°. Other types are mechanical, optical and pixel vignetting. — [Wikipedia: Vignetting](https://en.wikipedia.org/wiki/Vignetting)
- Vignetting is added in post-processing by darkening or masking edges, for artistic effect, a retro look, or to draw the eye to the center. — [Wikipedia: Vignetting](https://en.wikipedia.org/wiki/Vignetting)
- Smoothstep: S(x) = 3x² − 2x³ on [0,1], clamped outside. The general form is `x = clamp((x - edge0)/(edge1 - edge0)); return x*x*(3 - 2*x);`. Smootherstep: 6x⁵ − 15x⁴ + 10x³. — [Wikipedia: Smoothstep](https://en.wikipedia.org/wiki/Smoothstep)

### Inferences
These are the algorithm design for the learner, derived from the formulas above; no single source gives this exact recipe.
- Center: `cx = (w - 1) / 2.0`, `cy = (h - 1) / 2.0`. Use float so even widths get a true pixel-center midpoint.
- Circular normalization: `d = sqrt(dx*dx + dy*dy)` and `maxD = sqrt(cx*cx + cy*cy)` (the corner distance), so `n = d / maxD` is in [0,1] and corners reach exactly 1.
- Elliptical normalization for non-square images: `n = sqrt((dx/cx)^2 + (dy/cy)^2)`. Edge midpoints reach 1 and corners reach ≈1.414, so clamp n to 1, or divide by sqrt(2) to make the corners 1.
- Falloff options, with n in 0..1 and the factor = brightness multiplier:
  - Linear: `f = 1 - strength * n`.
  - Quadratic: `f = 1 - strength * n*n`, gentler in the middle and the common default.
  - Smoothstep: `f = 1 - strength * smoothstep(inner, outer, n)`. This leaves the center region (n < inner) untouched and fades smoothly to full darkening at `outer`. Typical inner ≈ 0.3–0.5 and outer ≈ 1.0.
  - cos⁴: treat n as proportional to an angle θ = n·θmax, then `f = pow(cos θ, 4)`. Blend with strength as `f = 1 - strength*(1 - cos^4)`.
- Strength mapping: with strength in 0..1, 0 means no change and 1 means corners go fully black (for linear/quadratic). Clamp strength to 0..1, or clamp f to [0,1], so f never goes negative.
- Apply: `r = clamp(0, 255, r * f)` and likewise for g and b. Multiplying by f ≤ 1 can't overflow, but rounding (`+0.5f`) avoids systematic darkening from truncation.
- Loop structure: the factor depends on (x, y), so iterate `for y` / `for x` with `i = y*w + x` rather than a flat range-for. Precompute `maxD` (and anything else independent of the pixel) outside the loops.
- Vignette is not a pure point operation: it depends on position, not just value. So a 256-entry LUT doesn't apply directly. You could precompute a w×h float mask once and reuse it.

### Gaps
- I did not find an authoritative standard formula for a "vignette strength" parameter. GIMP's and ImageMagick's vignette implementations were not fetched. The recipes above are reasoned designs, not cited specifications.

## Q6. Lookup tables (LUT) as an optimization for point operations

### Takeaway
Any filter where the output channel depends only on that same channel's input value can be precomputed into `unsigned char lut[256]` once, then applied per pixel as `v = lut[v]`. Threshold-on-a-channel, contrast and brightness are like this. Sepia and grayscale mix channels, so a single 256-entry LUT doesn't fit. Vignette depends on position, so it doesn't fit either.

### Cited Findings
- "In the case of an 8-bit resolution, a LUT is a table of 256 elements." The index is the input gray level and the element is the output value. — [NI Vision: Lookup tables](https://www.ni.com/docs/en-US/bundle/ni-vision/page/lookup-tables.html)
- AMD Vitis Vision defines LUT as Iout(x,y) = LUT[Iin(x,y)], with a 256-entry unsigned char table, 8-bit input, and output of the same type. — [AMD Vitis Vision LUT](https://docs.amd.com/r/2023.2-English/Vitis_Libraries/vision/api-reference.html_2_69)
- A 256-entry table can change brightness/contrast by reshaping the response curve. — [Apple Accelerate applyLookup](https://developer.apple.com/documentation/accelerate/vimage/pixelbuffer/applylookup(_:destination:)-5r7bq.md)
- Histogram equalization is a LUT computed from the image content. — [NI Vision: Lookup tables](https://www.ni.com/docs/en-US/bundle/ni-vision/page/lookup-tables.html)

### Inferences
- The benefit is doing the float math and clamp 256 times instead of 3·w·h times. For a 1920×1080 image that is ~6.2M channel evaluations reduced to 256 plus cheap array reads.
- Contrast step by step: (1) compute F once; (2) `for v in 0..255: lut[v] = clamp(0,255, round(F*(v-128)+128))`; (3) for each pixel, `p.r = lut[p.r]`, and the same for g and b.
- Grayscale can still partly use tables: three 256-entry `int` tables (`rT[v] = 77*v`, `gT[v] = 150*v`, `bT[v] = 29*v`). Then `Y = (rT[r] + gT[g] + bT[b]) >> 8`. This is optional and mostly educational, since modern CPUs multiply fast.
- Threshold on luma: compute Y with the grayscale formula, then compare. A LUT over Y (`lut[Y] = Y < t ? 0 : 255`) works, but the comparison is already trivial.
- For a beginner, write the straightforward version first and add a LUT as a second "optimization" exercise. Both versions must produce identical output, which makes a good self-test.

### Gaps
- No benchmark data was gathered on LUT vs direct float math for this specific project. The speedup is likely small for images of typical hobby size.
