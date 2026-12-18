# Convolution-based image filters (box blur, Gaussian, sharpen, unsharp mask, 3x3 convolution) in plain C++

Context: the image is `std::vector<Pixel>` (`struct Pixel { unsigned char r,g,b; }`), row-major, `index = y*w + x`. Target functions are `applyBlur(p,w,h,r)` (box blur, radius r) and `applySharpen(p,w,h)`. Every channel (r, g, b) is filtered independently with the same math.

## What a convolution kernel is, how a 3x3 kernel is applied, and why weights sum to 1 or 0

### Takeaway
A kernel is a small grid of weights. To get each output pixel, lay the grid over the input pixel and its neighbours, multiply each neighbour by its weight, and add the results. Weights that sum to 1 keep overall brightness the same (blur, sharpen). Weights that sum to 0 make flat areas black and leave only the changes (edges).

### Cited Findings
- Convolution formula: g(x,y) = sum over i=-a..a, j=-b..b of ω(i,j)·f(x−i, y−j). Each output pixel is a weighted sum of the input pixels around it. It is not matrix multiplication. A kernel that isn't symmetric is technically flipped (strict convolution vs correlation). — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))
- Plain-English procedure: for each 3x3 block of input pixels, "multiply each pixel by the corresponding entry of the kernel and then take the sum". The sum becomes one output pixel. — [Setosa: Image Kernels explained visually](https://setosa.io/ev/image-kernels/)
- Standard kernels (Wikipedia):
  - Identity `0 0 0 / 0 1 0 / 0 0 0`
  - Edge detection `0 -1 0 / -1 4 -1 / 0 -1 0` and `-1 -1 -1 / -1 8 -1 / -1 -1 -1` (both sum to 0)
  - Sharpen `0 -1 0 / -1 5 -1 / 0 -1 0` (sums to 1)
  - Box blur `(1/9)·` an all-ones 3x3 grid
  - Gaussian 3x3 `(1/16)·(1 2 1 / 2 4 2 / 1 2 1)`
  - Gaussian 5x5 `(1/256)·(1 4 6 4 1 / 4 16 24 16 4 / 6 24 36 24 6 / 4 16 24 16 4 / 1 4 6 4 1)`
  - Unsharp-mask 5x5 `(−1/256)·` the same grid with a center of −476

  — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))
- Normalization divides each element by the sum of all elements so the kernel sums to 1. This keeps the average pixel as bright as in the original. — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))
- Effect of the kernel sum on brightness (Lode's tutorial):
  - Sum = 1: the image keeps "the same brightness as the original".
  - Sum > 1: a brighter image.
  - Sum < 1: a darker image.
  - Sum = 0: the result "isn't necessarily completely black, but it'll be very dark", because only edges survive.
  - The tutorial also gives a stronger sharpen, `-1 -1 -1 / -1 9 -1 / -1 -1 -1`. It is the 8-neighbour edge kernel with 1 added to the centre, so the sum goes from 0 to 1.

  — [Lode's Computer Graphics Tutorial: Image Filtering](https://lodev.org/cgtutor/filtering.html)
- Lode's tutorial uses a "factor" (multiply the sum, e.g. 1/9) and a "bias" (add afterwards). Emboss uses bias 128 so negative values show as shadow and positive values as light. — [Lode's tutorial](https://lodev.org/cgtutor/filtering.html)
- A common emboss kernel is `-2 -1 0 / -1 1 1 / 0 1 2`. It sums to 1. It gives a relief look, as if the image were lit from one corner. Mirroring it across the other diagonal gives emboss from the opposite direction. — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing)); [Aspose Emboss Filters](https://docs.aspose.com/imaging/net/developer-guide/manipulating-images/kernel-filters/emboss-filter); [Rosetta Code: Image convolution](https://rosettacode.org/wiki/Image_convolution)
- Setosa describes these kernels:
  - Blur de-emphasises differences between neighbouring pixels.
  - Sharpen emphasises those differences.
  - Outline/edge makes pixels with similar neighbours black and pixels with very different neighbours white.
  - Sobel shows differences in one direction.

  — [Setosa](https://setosa.io/ev/image-kernels/)
- Lode's tutorial also gives an "exact" floating-point 3x3 Gaussian, `0.077847 0.123317 0.077847 / 0.123317 0.195346 0.123317 / 0.077847 0.123317 0.077847`. — [Lode's tutorial](https://lodev.org/cgtutor/filtering.html)

### Inferences
- Pseudocode for a general 3x3 convolution on one channel, with float kernel `k[3][3]`:
  ```
  out = new buffer(w*h)
  for y in 0..h-1:
    for x in 0..w-1:
      sumR = sumG = sumB = 0      (int or float, NOT unsigned char)
      for ky in -1..1:
        for kx in -1..1:
          sx = clamp(x+kx, 0, w-1); sy = clamp(y+ky, 0, h-1)
          px = in[sy*w + sx]
          wgt = k[ky+1][kx+1]
          sumR += px.r*wgt; sumG += px.g*wgt; sumB += px.b*wgt
      out[y*w+x] = { clamp(round(sumR),0,255), ... }
  p = out
  ```
- With integer kernels like Gaussian /16, sum the integer products first and divide once at the end, e.g. `(sum + 8) / 16` to round. This avoids float rounding issues.
- Symmetric kernels (blur, sharpen, edge) give the same result with or without the "flip". The flip only matters for directional kernels such as emboss or Sobel. For a beginner, the mirrored output looks like light coming from the opposite side.

### Gaps
- Setosa's page does not print the numeric values of its kernels, so the emboss and outline values come from Wikipedia, Aspose and Rosetta Code, not Setosa.
- Szeliski's book (chapter 3) is behind a download form ([szeliski.org/Book](https://szeliski.org/Book/)) and was not read. Nothing here is cited from it.

## Box blur with radius r: naive cost, box size, edge handling

### Takeaway
A box blur sets each pixel to the plain average of the (2r+1)×(2r+1) square around it. Done naively, that costs about (2r+1)² reads per pixel, so the cost grows with r². Near the borders the square sticks out of the image, so you have to decide what "outside" means. For a blur, clamp-to-edge or count-only-valid are the beginner-friendly choices.

### Cited Findings
- In a box blur, "each pixel in the resulting image has a value equal to the average value of its neighboring pixels". It is a low-pass filter. Radius 1 is the 3x3 kernel of 1/9s. — [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)
- Wikipedia's simple pseudocode skips edge pixels and leaves them unblurred. It suggests extending the boundary (mirror, constant or fixed colour) instead. — [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)
- Ivan Kutskir's algorithm 2 box blur averages a (2·br+1)² square and clamps coordinates to the image. — [Ivan Kutskir, Fastest Gaussian Blur](https://blog.ivank.net/fastest-gaussian-blur.html)
- Edge-handling modes (Wikipedia):
  - **Extend** (clamp): border pixels are "conceptually extended as far as necessary".
  - **Wrap**: the image is treated as tiled, so values come from the opposite edge.
  - **Mirror**: "attempting to read a pixel 3 units outside an edge reads one 3 units inside the edge instead".
  - **Crop/avoid overlap**: output pixels that would need outside values are skipped, so the output shrinks. Example: a 10×10 kernel on a 32×32 image gives 23×23.
  - **Kernel crop**: kernel elements outside the image are ignored and normalization is adjusted. This is the same as "count only valid pixels".
  - **Constant**: outside pixels take a fixed value, usually black.

  — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))
- Lode's tutorial uses wrap-around because it "can easily be done with a modulo division". Zero (black) is the other option it mentions. — [Lode's tutorial](https://lodev.org/cgtutor/filtering.html)
- Setosa's demo treats outside pixels as black. — [Setosa](https://setosa.io/ev/image-kernels/)

### Inferences
- Naive pseudocode for `applyBlur(p,w,h,r)` using count-only-valid:
  ```
  out = copy-sized buffer
  for y, x:
    sR=sG=sB=0; n=0
    for dy in -r..r: for dx in -r..r:
      nx=x+dx; ny=y+dy
      if 0<=nx<w and 0<=ny<h: add p[ny*w+nx] to sums; n++
    out[y*w+x] = sums / n   (rounded)
  ```
  Clamp variant: always add `p[clamp(ny)*w + clamp(nx)]` and divide by (2r+1)².
- Cost: the box has (2r+1)² pixels. That is 121 for r=5 and 441 for r=10, per pixel and per channel.
- Visual effects of each edge mode (my reasoning from the definitions above):
  - **Constant black** darkens the borders into a dark vignette.
  - **Wrap** bleeds colour from the opposite side, e.g. sky colour appearing at the bottom edge.
  - **Clamp** and **mirror** both look natural. Clamp slightly over-weights the edge pixel itself.
  - **Count-only-valid** also looks natural and needs no special lookups.
  - **Skip** leaves an unblurred frame r pixels wide.
- Sum types: the maximum sum is 255·(2r+1)², which fits easily in a 32-bit int for any practical r. For r=100 it is about 10.3 million.

### Gaps
- No source gave a side-by-side visual comparison of the edge modes. The visual-effect notes above are reasoned from the definitions.

## Separability: horizontal pass then vertical pass

### Takeaway
A 2D box or Gaussian blur equals blurring every row first, then every column of that result. Each pixel then costs about 2·(2r+1) reads instead of (2r+1)², so the cost is O(r) instead of O(r²).

### Cited Findings
- "The box blur is a separable filter": it can be done as two 1D passes (horizontal and vertical) of 2r+1 pixels each, which reduces cost "from O(Nr²) to O(Nr)". — [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)
- Gaussian blur is separable. It "can be applied to a two-dimensional image as two independent one-dimensional calculations". Cost is proportional to kernel width + height instead of width × height. — [Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)
- Ivan Kutskir shows that averaging the horizontal blurs vertically gives exactly the full 2D box average. Timing on an 800×200 image:

  | Method | r=5 | r=10 |
  |---|---|---|
  | 2D box (O(n·r²)) | 586 ms | 2437 ms |
  | Separable (O(n·r)) | 230 ms | 435 ms |

  — [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)

### Inferences
- The 3x3 Gaussian is separable as an outer product: `(1 2 1)/4` applied horizontally, then `(1 2 1)/4` vertically, equals the `(1/16)` 3x3 kernel. Multiplying the 1D vectors together gives the 2D grid.
- The 3x3 sharpen kernel is *not* separable, which is why it is usually applied as a direct 3x3 convolution. That costs only 9 reads per pixel anyway.
- Implementation: you need a temporary buffer. Pass 1 goes from `p` to `tmp` (rows) and pass 2 goes from `tmp` to `p` (columns). Keep the intermediate in int/float, or at least round carefully, to avoid compounding rounding error.
- With clamp edges, separable and 2D clamp give identical results. With count-only-valid, separable is also exact, because the valid region is a rectangle.

### Gaps
- None significant.

## Sliding-window (running-sum) box blur and summed-area tables

### Takeaway
Neighbouring windows in a row share all but two pixels. So keep a running total: add the pixel entering the window and subtract the one leaving. That makes each pixel O(1) regardless of r. A summed-area table (integral image) is the 2D alternative: precompute it once, then any rectangle sum costs 4 lookups.

### Cited Findings
- "Instead of discarding the sum for each pixel, the algorithm re-uses the previous sum," subtracting the outgoing pixel and adding the incoming one. Cost becomes O(N). A summed-area table can be used similarly. — [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)
- Ivan Kutskir's recurrence is `b[j+1] = b[j] + f[j+r+1] − f[j−r]`. His per-row algorithm with clamp-to-edge is MIT-licensed; this is a paraphrase:
  - `fv` = first pixel of the row, `lv` = last pixel.
  - Initial `val = (r+1)·fv + sum(src[0..r−1])`. This is the window centred before index 0, with the outside-left samples counted as `fv`.
  - Phase 1 (first r+1 outputs): `val += src[next] − fv`.
  - Phase 2 (middle): `val += src[next] − src[leaving]`.
  - Phase 3 (last r outputs): `val += lv − src[leaving]`.
  - Each output is `round(val / (2r+1))`.
  - The vertical pass is identical along columns.

  — [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)
- Ivan Kutskir's timings for the running-sum version: 32 ms at r=5 and 34 ms at r=10, effectively independent of r. The separable O(n·r) version took 230 and 435 ms. — [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)
- Summed-area table: it is built in one pass with `I(x,y) = i(x,y) + I(x,y−1) + I(x−1,y) − I(x−1,y−1)`. Any rectangle sum is `I(D) + I(A) − I(B) − I(C)`, which is "exactly four array references regardless of the area size". The sum type "may need to be different from and larger than" the pixel type to avoid overflow. — [Wikipedia: Summed-area table](https://en.wikipedia.org/wiki/Summed-area_table)
- Kovesi's "Fast Almost-Gaussian Filtering" (2010) uses separable moving-average filters and summed-area tables. — [OpenIMAJ FFastGaussianConvolve docs](https://openimaj.org/apidocs/src-html/org/openimaj/image/processing/convolution/FFastGaussianConvolve.html)

### Inferences
- Simpler beginner version of the running sum, using count-only-valid edges, for one row:
  ```
  sum = 0; count = 0
  for i in 0..min(r, w-1): sum += row[i]; count++      // window for x=0 covers [0..r]
  for x in 0..w-1:
    out[x] = sum / count
    add = x + r + 1;  if add < w:  sum += row[add]; count++
    rem = x - r;      if rem >= 0: sum -= row[rem]; count--
  ```
  Run this for every row (p→tmp), then the same thing for every column (tmp→p). Keep separate sums for r, g and b.
- Summed-area table for an image of w×h: use a (w+1)×(h+1) table with a zero first row and column, which avoids special cases at the edges. Max value is 255·w·h. For a 4000×3000 image that is about 3.06 billion, which overflows a signed 32-bit int (max about 2.147 billion). Use `uint32_t` (max about 4.29 billion) or `int64_t` for safety.
- Sliding window vs summed-area table: the sliding window needs only one row-sized temporary per pass. The SAT needs a full (w+1)(h+1)×3 table of 32/64-bit values, but handles any r with one pass and is easy to reason about.

### Gaps
- Kovesi's paper text itself was not retrieved. Its content is cited only via secondary sources.

## Gaussian blur: formula, sigma vs radius, 1D kernel, 3-box approximation

### Takeaway
A Gaussian blur is a weighted average where weights fall off as a bell curve, e^(−x²/(2σ²)). Weights beyond about 3σ are negligible, so the kernel radius is about 3σ. Build a 1D kernel, divide by its sum, and apply it horizontally then vertically. Three successive box blurs with well-chosen widths look almost identical (about 0.04% average error) and run in O(1) per pixel.

### Cited Findings
- The 2D Gaussian is the product of two 1D Gaussians, one per axis. The standard form is G(x) = (1/√(2πσ²))·e^(−x²/(2σ²)) and G(x,y) = (1/(2πσ²))·e^(−(x²+y²)/(2σ²)). Ivan Kutskir's algorithm 1 uses the weight `exp(−(dx²+dy²)/(2σ²)) / (2πσ²)`, which matches. — [Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur); [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)
- Pixels beyond 3σ "have a small enough influence" to be treated as zero, so a program "need only calculate a matrix with dimensions ⌈6σ⌉ × ⌈6σ⌉". — [Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)
- Ivan Kutskir's direct version uses a smaller cut-off, a radius of `ceil(σ·2.57)`, and divides by the accumulated weight sum. — [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)
- A discretised kernel may not sum to 1, which brightens or darkens the image. Fix this by "dividing each term in the kernel by the sum of all terms". Wikipedia's 7×7 example for σ=0.84089642 has a centre of 0.22508352. — [Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)
- Successive Gaussian blurs equal one blur whose radius is √(sum of squares). For example, blurs of 6 and 8 give one blur of 10. — [Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)
- By the central limit theorem, "repeated application of a box blur will approximate a Gaussian blur". Klingemann's "stack blur" (weights 1,2,3,2,1) is a one-pass alternative. — [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)
- Wells (1986) proposed building Gaussian filters from a cascade of simple uniform filters, motivated by the central limit theorem. Citation: W. M. Wells III, IEEE TPAMI vol. PAMI-8 no. 2, pp. 234–239. — [Scilit record](https://scilit.net/publications/808ca069ec41e4fb3ec203b7772227cd); [ISC record](https://manuscript.isc.ac/Inventory/49/1123890.htm)
- Ivan Kutskir's `boxesForGauss(σ, n)` gives n odd box widths whose combined variance is about σ²:
  - `wIdeal = sqrt(12σ²/n + 1)`
  - `wl = floor(wIdeal)`, decremented if even
  - `wu = wl + 2`
  - `mIdeal = (12σ² − n·wl² − 4n·wl − 3n) / (−4·wl − 4)`, then `m = round(mIdeal)`
  - The first m boxes have width wl and the rest wu. Box radius = (width−1)/2.
  - Average error against the true Gaussian is 0.04% per pixel. The article reports Photoshop at 0.09%.

  — [Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)
- Iterated-box approximations are less accurate for small σ (≤ about 2). The achieved σ oscillates around the target, and boundary handling is approximate. Implementations typically use 3 to 6 iterations. — [stbiFastGaussianBlur (GitHub)](https://github.com/ImageProcessing-ElectronicPublications/stbiFastGaussianBlur); [OpenIMAJ docs](https://openimaj.org/apidocs/src-html/org/openimaj/image/processing/convolution/FFastGaussianConvolve.html)
- Gwosdek et al. (SSVM 2011) "extended box filter" supports fractional radii and approximates the Gaussian more closely while staying linear-time. — [Gwosdek et al.](https://www.mia.uni-saarland.de/Publications/gwosdek-ssvm11.pdf); [Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)

### Inferences
- Steps to build a 1D Gaussian kernel:
  ```
  R = ceil(3*sigma)
  for i in -R..R: k[i+R] = exp(-(i*i)/(2*sigma*sigma))
  s = sum(k);  k[i] /= s
  ```
  The 1/(√(2π)σ) constant can be skipped because normalization cancels it.
- The `12σ²` in `wIdeal` comes from the variance of a uniform box of width w, which is (w²−1)/12. n boxes add variances, so n·(w²−1)/12 = σ² gives w = √(12σ²/n + 1). This is my derivation, consistent with Ivan's formula.
- Worked example for σ=2, n=3: wIdeal = √(17) ≈ 4.12, so wl = 3 and wu = 5. mIdeal = (48 − 27 − 36 − 9)/(−16) = 1.5, so m = 2 under round-half-away-from-zero (JS `Math.round`; C++ `std::round` gives the same here). The boxes are 3, 3, 5, with radii 1, 1, 2. Check: variance = 2·(8/12) + 24/12 ≈ 3.33, close to σ² = 4. The approximation is rough at small σ, consistent with the stbi note.
- A simple mapping for the user's API: treating the box radius r as "blur strength" is fine. If they later add `applyGaussian(p,w,h,sigma)`, the 3-box approach reuses `applyBlur` three times.

### Gaps
- Exact accuracy figures from Kovesi's and Wells' papers were not retrieved, only the abstracts and secondary summaries.

## Unsharp mask, threshold, and relation to the 3x3 sharpen kernel

### Takeaway
Unsharp masking: blur a copy, subtract it from the original to get the "detail", then add amount × detail back: `sharp = orig + amount·(orig − blur)`. A threshold skips pixels whose detail is too small, which avoids amplifying noise. The 3x3 sharpen kernel is exactly this formula with a tiny 5-pixel "plus" blur and amount = 5, collapsed into one kernel.

### Cited Findings
- The formula is "sharpened = original + (original − blurred) × amount". — [Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)
- Parameters (Wikipedia):
  - **Amount** controls "the magnitude of each overshoot", i.e. contrast at edges.
  - **Radius** sets the scale of edges enhanced. Large radii cause halos, "a detectable faint light rim around objects".
  - **Threshold** sets the minimum brightness change that gets sharpened, which prevents speckling in smooth areas.
  - Typical starting values: radius 0.5–2 px and amount 50–150%.
  - A large radius (30–100 px) with a small amount (5–20%) gives local contrast enhancement.

  — [Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)
- The 3x3 sharpen kernel (centre 5, four −1s, corners 0) follows from the USM equation using a uniform 5-pixel blur and an amount of 5. — [Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)
- USM "may create unwanted conspicuous edge effects or increase image noise". — [Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)
- GIMP's threshold sets "the minimum difference in pixel values that indicates an edge where sharpen must be applied". This protects smooth areas such as skies and faces. GIMP ranges: radius 0–1500, amount 0–300, threshold 0.0–1.0. — [GIMP docs: Unsharp Mask](https://docs.gimp.org/2.10/en/gimp-filter-unsharp-mask.html)
- The 5×5 unsharp kernel `(−1/256)·[Gaussian 5×5 with centre −476]` equals amount 1, threshold 0. — [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))

### Inferences
- Algebra check for the 3x3 kernel. Let B be the plus-shaped blur with five 1/5 weights. Then orig + k·(orig − B) has a centre of 1 + k − k/5 and neighbours of −k/5. For k = 5 that gives centre 5 and neighbours −1, matching the kernel.
- Same check for the 5×5 unsharp kernel: 2·identity − Gaussian5 has centre 2 − 36/256 = 476/256, and the other entries are −G/256. That matches the (−1/256) form with −476 at the centre.
- USM pseudocode per channel:
  ```
  blurred = blur(copy of p)            // e.g. applyBlur with small r, or 3x3 Gaussian
  for each pixel i, each channel c:
     diff = int(orig) - int(blurred)
     if abs(diff) < threshold: out = orig
     else: out = clamp(round(orig + amount*diff), 0, 255)
  ```
  Use threshold in 0–255 units for 8-bit data.
- Equivalent per-pixel form for the simple 3x3 sharpen: `5·C − N − S − E − W`, using clamped neighbours at the borders. On a flat area it gives 5C − 4C = C, so nothing changes. That is why the sum must be 1.

### Gaps
- The source didn't settle whether the 3x3 sharpen kernel is "identity minus the Laplacian". It is algebraically: identity + 1 × the `0 -1 0 / -1 4 -1 / 0 -1 0` edge kernel. Wikipedia's USM page does not use that wording.

## Why output goes to a separate buffer; summing in int/float and clamping to 0..255

### Takeaway
Always read from the original and write to a new buffer. Updating in place means later pixels would average already-blurred neighbours, which skews the result toward one direction. Accumulate in `int` or `float`, never `unsigned char`, because sums exceed 255 and sharpen goes negative. Clamp to 0..255 before storing.

### Cited Findings
- Lode's tutorial reads from `image` and writes to a separate `result`. It says results outside the range can be truncated so "values smaller than 0 are made 0 and values larger than 255 are set to 255". Taking the absolute value of negatives is an alternative used for edge display. — [Lode's tutorial](https://lodev.org/cgtutor/filtering.html)
- The factor and bias approach multiplies the sum by the factor, then adds the bias (e.g. +128 for emboss). — [Lode's tutorial](https://lodev.org/cgtutor/filtering.html)
- Summed-area tables need a wider sum type than the pixel type to avoid overflow. — [Wikipedia: Summed-area table](https://en.wikipedia.org/wiki/Summed-area_table)

### Inferences
- In-place is wrong because pixel (x,y) would read the *already modified* (x−1,y) and (x,y−1). Errors pile up toward the bottom-right. For sharpen, overshoot would compound.
- `unsigned char` arithmetic overflows silently: 200 + 100 wraps to 44. In C++, `a.r + b.r` is promoted to `int`, but storing back into a `unsigned char` variable wraps. Use `int sum` and `std::clamp(sum, 0, 255)` (C++17, `<algorithm>`) before casting.
- Sharpen example: centre 10 with four neighbours of 200 gives 5·10 − 800 = −750. That clamps to 0, producing the black edge "overshoot" that makes edges crisp. A centre of 250 with neighbours 0 gives 1250, which clamps to 255.
- For rounding when dividing ints: `(sum + n/2) / n` for non-negative sums, or `std::lround(float)`.
- Final step: `p = std::move(out);` or `p.swap(out);` replaces the image cheaply.

### Gaps
- No single authoritative source states the in-place problem in words. Lode's tutorial only shows it implicitly, through separate buffers in its code.
