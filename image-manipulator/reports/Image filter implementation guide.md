# Fix four bugs, then build filters smallest-first

Every remaining filter in `learn.cpp` belongs to one of three families, and each family has one rule you have to learn. **Point filters** (grayscale, threshold, contrast, sepia) change each pixel using only that pixel's own values, so they can safely run in place. **Neighborhood filters** (blur, Gaussian, sharpen, any 3x3 kernel) compute each output pixel as a weighted sum of the pixels around it. They must read from the untouched original, write into a separate `out` buffer, add up in `int` or `float`, and clamp to 0..255 before storing. **Glitch effects** are mostly deliberate copy errors: rows copied from the wrong x, channels read from the wrong place, or runs of pixels sorted by brightness. Before writing any new filter, fix four existing problems. Your `clamp(low, high, v)` is called as `clamp(v, 0, 255)`, which turns almost every pixel black in brightness and contrast. The stray `for(int)` at line 151 stops the file compiling. The Makefile's `test` target is blocked by a file called `test`. And `rand()` without a real seed gives the same "random" noise on every run. This guide explains the idea, formula, kernel values and step-by-step algorithm for each of your stubs, plus a self-check you can run in your head, and leaves the actual C++ for you to write. Work in this order: grayscale, threshold, contrast, sepia, vignette, box blur, sharpen, glitch. Then try the stretch goals: separable and running-sum blur, Gaussian, unsharp mask, pixel sorting and real databending.

## Four existing bugs teach the rules every filter needs

**The clamp argument-order bug is the most important lesson in the project.** Your function is declared `int clamp(int low, int high, int v)`, but `applyBrightness` and `applyContrast` call it as `clamp(p[i].r + amt, 0, 255)`. C++ matches arguments by position, not by name, so inside the function `low` holds the pixel value, `high` is 0 and `v` is 255. Trace it with a pixel value of 100. The first test asks whether 255 < 100, which is false. The second asks whether 255 > 0, which is true, so the function returns 0. **Every in-range pixel becomes black.** A value above 255, such as 300, passes the first test and comes back as 300 unclamped. Storing 300 in an `unsigned char` keeps only the value modulo 256, which is 44. C++ arithmetic on `unsigned char` is actually done in `int` (integral promotion), so the expression itself is correct. The damage happens when you store the result: the value wraps modulo 2^8 ([cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)). There are three fixes, best first. You can delete your own clamp and use C++17's `std::clamp(v, lo, hi)` from `<algorithm>`, which puts the value *first* ([cppreference: std::clamp](https://en.cppreference.com/w/cpp/algorithm/clamp)). You can reorder your parameters to match that order. Or, at minimum, rewrite every call as `clamp(0, 255, v)`. Two small catches apply to `std::clamp`. All three arguments must be the same type, so a `double` value needs `0.0, 255.0`. And it returns a reference, so store the result in a plain variable, not in a `const int&` ([cppreference: std::clamp](https://en.cppreference.com/w/cpp/algorithm/clamp)).

The stray `for(int)` at line 151 of `applyBlur` is a half-typed loop header, so the compiler rejects the whole file until you finish it or delete it. A file that doesn't compile hides every other mistake, so fix this first.

The Makefile problem is a classic. Make treats every target name as a file name. A file named `test` already exists in your folder and `test` has no newer prerequisites, so `make test` reports "up to date" and runs nothing. The GNU make manual describes exactly this case. Its fix is to list the target under `.PHONY`, so its recipe runs "regardless of whether there is a file" with that name ([GNU make: Phony Targets](https://www.gnu.org/software/make/manual/html_node/Phony-Targets.html)). Add a line like `.PHONY: all test clean`, then delete or rename the stray file so it can't confuse you later. While you're in the Makefile, compile with `-Wall -Wextra`. In C++, `-Wall` turns on `-Wsign-compare`, which flags your `for (int i = 0; i < p.size(); i++)` loops, because they compare a signed `int` with an unsigned size ([GCC Warning Options](https://gcc.gnu.org/onlinedocs/gcc/Warning-Options.html)). Those loops work for normal images. Still, get in the habit of writing `std::size_t i`, or a range-for `for (Pixel& px : p)`. Don't forget the `&`: without it you change a copy and the image stays the same.

Finally, the random numbers. If `rand()` runs before `srand()` has ever been called, it behaves as if it had been seeded with `srand(1)`. The same seed always gives the same sequence ([cppreference: std::srand](https://en.cppreference.com/w/cpp/numeric/random/srand)). So `applyNoise`, and any glitch you build on `rand()`, produces identical output on every run. That repeatability is useful while debugging. For real variety, switch to `<random>`. Create one `std::mt19937` engine, seeded either with a fixed number (repeatable) or with `std::random_device{}()` (different each run), and draw numbers through `std::uniform_int_distribution<>(a, b)`. That distribution returns values in the *closed* range [a, b] ([cppreference: uniform_int_distribution](https://en.cppreference.com/w/cpp/numeric/random/uniform_int_distribution)). cppreference also warns that `rand()` makes no quality guarantees and that `rand() % n` is biased ([cppreference: rand](https://en.cppreference.com/w/c/numeric/random/rand)). Create the engine once, not inside the pixel loop. A good design is to let the user pass a seed on the command line.

**Self-check:** before your fix, what does `applyBrightness(p, 10)` do to a pixel of (100, 150, 200)? It becomes (0, 0, 0), which is the bug. After the fix it should be (110, 160, 210).

| Order | Function | Family | New idea it teaches |
|---|---|---|---|
| 1 | `applyGrayscale` (upgrade) | point | weighted sums, rounding |
| 2 | `applyThreshold` | point | reusing a helper, `<` vs `<=` |
| 3 | `applyContrast` (use `amt`) | point | float factor, clamping before narrowing |
| 4 | `applySepia` | point | reading all inputs before writing |
| 5 | `applyVignette` | position | x/y from index, distance, falloff curves |
| 6 | `applyBlur` (naive) | neighborhood | `out` buffer, edge handling, sums in `int` |
| 7 | `applySharpen` / 3x3 convolution | neighborhood | kernels, negative sums |
| 8 | `applyGlitch` (slice shift) | glitch | `<random>`, wrap-around modulo |
| 9+ | separable/running-sum blur, Gaussian, unsharp mask, pixel sort, databending | stretch | performance, `std::sort`, file bytes |

## Point filters need one formula and one clamp each

### Grayscale should weight green about six times more than blue

Your current `(r+g+b)/3` treats the three channels as equally bright, but they aren't. **Human vision is most sensitive to green and least sensitive to blue**, so the standard grayscale formulas give green the largest weight ([Wikipedia: Grayscale](https://en.wikipedia.org/wiki/Grayscale)). There are two common sets of weights. Rec. 601, from SD video, uses **0.299R + 0.587G + 0.114B**. Rec. 709, used for HDTV and sRGB, uses **0.2126R + 0.7152G + 0.0722B** ([Wikipedia: Luma (video)](https://en.wikipedia.org/wiki/Luma_(video))). Either is fine. Intel's IPP library uses the 601 weights ([Intel IPP RGBToGray](https://www.intel.com/content/www/us/en/docs/ipp/developer-guide-reference/2026-1/rgbtogray.html)). CSS's `grayscale()` filter uses the 709 weights directly on ordinary pixel values ([W3C Filter Effects](https://www.w3.org/TR/filter-effects-1/)).

To be strict about terms: these weights applied straight to 8-bit values give *luma*, not true luminance. The textbook route first converts each channel to linear light, then weights it, then converts back ([Wikipedia: Grayscale](https://en.wikipedia.org/wiki/Grayscale)). Simple tools, CSS included, skip that step, and so can you.

You can also stay in integers: compute `(77*r + 150*g + 29*b + 128) >> 8`. This is a standard fast form of the 601 weights. It appears in MRPT's C++ image code, and the +128 makes it round instead of truncate ([MRPT CImage_SSE3](https://docs.mrpt.org/reference/1.5.5/_c_image___s_s_e3_8cpp_source.html)). Because 77 + 150 + 29 = 256, `>> 8` is the same as dividing by 256. White therefore maps to exactly 255, and the result can never overflow. If you prefer floats, round with `std::lround` rather than a plain cast. A plain cast truncates, which nudges everything slightly darker ([cppreference: std::round](https://en.cppreference.com/w/cpp/numeric/math/round)). The algorithm is: for each pixel, compute Y once from the original r, g and b, then write Y into all three channels. Make this a small helper function, `luma(px)`, because threshold, pixel sorting and possibly vignette will all reuse it.

**Self-check:** with the plain average, pure green (0,255,0) and pure blue (0,0,255) both become gray 85. With the 601 weights, what do they become? Green becomes about 150 and blue about 29, which matches how bright they actually look. And pure white must still come out as 255.

### Threshold is grayscale plus one comparison

Simple thresholding replaces each pixel with black if its intensity is below a cutoff T, and with white otherwise ([Wikipedia: Thresholding](https://en.wikipedia.org/wiki/Thresholding_(image_processing))). Your commented-out `applyThreshold(p, t)` therefore needs only three steps for each pixel. Compute `luma(px)`. Compare it with `t`. Set all three channels to 0 or 255. Decide on purpose whether the test is `<` or `<=`, and write that choice in a comment so `t = 128` behaves predictably. Clamp `t` to 0..255, or simply note that t ≤ 0 makes every pixel white and t > 255 makes every pixel black.

As a stretch goal, try picking `t` automatically with **Otsu's method**. Build a 256-bin histogram of luma values. For every candidate t, split the pixels into a "below" group and an "above" group. Compute each group's weight ω (its share of the pixels) and its mean brightness μ. Keep the t that maximizes ω0·ω1·(μ0 − μ1)², the variance between the groups. Running sums turn this into a single pass over the histogram ([Wikipedia: Otsu's method](https://en.wikipedia.org/wiki/Otsu%27s_method)). Use `double` for the variance, because counts times squared levels overflow `int` on large images.

**Self-check:** with t = 128 and the rule "below t means black", what does mid-gray (128,128,128) become? White. Pure red (255,0,0) has a 601 luma of about 76, so it becomes black.

### Contrast should actually use `amt`

Your current contrast is the right shape but hard-codes the factor 2. Contrast **scales each channel's distance from mid-gray**: out = F·(v − 128) + 128, then clamp. The W3C defines CSS `contrast(amount)` the same way, as a straight-line mapping on values from 0 to 1 with slope = amount and intercept = −0.5·amount + 0.5. With amount 0 every pixel becomes solid gray ([W3C Filter Effects](https://www.w3.org/TR/filter-effects-1/)). There are two good ways to turn your `int amt` into F.

The beginner-friendly way is to treat `amt` as a percentage: F = amt / 100.0, so 100 means unchanged, 200 doubles contrast and 50 halves it. Watch out for integer division here. `amt / 100` with two ints gives 0 or 1 (or another whole number) and throws away the fraction, so at least one side must be a `double` or `float`.

The other way is the widely copied slider formula from dfstudios, with C from −255 to +255: **F = 259·(C + 255) / (255·(259 − C))**. Each channel then becomes Truncate(F·(v − 128) + 128), and F must be floating point ([dfstudios: Contrast Adjustment](https://www.dfstudios.co.uk/articles/programming/image-programming-algorithms/image-processing-algorithms-part-5-contrast-adjustment/)). Be careful with it: in the article's comments, the author says 259 is a rounded constant and that he can't remember where the formula came from ([dfstudios](https://www.dfstudios.co.uk/articles/programming/image-programming-algorithms/image-processing-algorithms-part-5-contrast-adjustment/)). If you use it, sanity-check it yourself. C = 0 should give F = 1, and C = −255 should give F = 0. Restrict C to at most 255, because C = 259 divides by zero.

Contrast is also the natural place to learn **lookup tables**. A filter whose output channel depends only on that channel's own input value can be computed in advance for all 256 possible inputs ([NI Vision: Lookup tables](https://www.ni.com/docs/en-US/bundle/ni-vision/page/lookup-tables.html)). Fill `lut[v]` for v = 0..255 once, with the math and the clamp inside that loop. Then each pixel is just `p.r = lut[p.r]`, and the same for g and b. Write the direct version first and the LUT version second. They must produce identical images, which makes a good built-in test. Grayscale and sepia mix channels together, so a single 256-entry table can't do them.

**Self-check:** with F = 2, what happens to 128, 200 and 64? 128 stays 128. 200 maps to 272, which clamps to 255. 64 maps to 0. With F = 1 the image must be unchanged, and with F = 0 it must be flat gray.

### Sepia is a 3x3 color matrix whose rows sum above 1

The standard sepia coefficients are:

| Output | ×R | ×G | ×B | Row sum |
|---|---|---|---|---|
| R′ | 0.393 | 0.769 | 0.189 | 1.351 |
| G′ | 0.349 | 0.686 | 0.168 | 1.203 |
| B′ | 0.272 | 0.534 | 0.131 | 0.937 |

The most authoritative published source for these numbers is the W3C spec, which uses them for CSS `sepia(1)` ([W3C Filter Effects](https://www.w3.org/TR/filter-effects-1/)). The popular "recommended by Microsoft" label traces back to forum posts, so treat it as folklore ([nesdev forum](https://nesdev.nes.science/f21/t13332.xhtml)). Two lessons are hidden in this table. First, the red and green rows add up to more than 1, so bright pixels overflow and **clamping is required**. Second, if you write `p.r = ...` and then compute the new green using `p.r`, you are using the *new* red value. That is a classic order-of-operations bug. Copy r, g and b into local variables first, compute all three outputs, clamp them, and only then write them back. For a gentler effect, blend between the original and the sepia result: out = orig + k·(sepia − orig). The W3C spec does the same thing when the amount is less than 1 ([W3C Filter Effects](https://www.w3.org/TR/filter-effects-1/)).

**Self-check:** what should pure white become? About (255, 255, 239): red (≈344) and green (≈307) clamp to 255, and blue is 0.937 × 255 ≈ 239. Black must stay black.

## Vignette is the first filter that needs x and y

A vignette darkens pixels according to *where* they are, not what color they are. Real lenses darken toward the edges approximately by the "cosine fourth" law: brightness is about 87% of the center value at a 15° angle and about 56% at 30° ([Wikipedia: Vignetting](https://en.wikipedia.org/wiki/Vignetting)). Photographers also add vignetting afterwards to draw the eye toward the center ([Wikipedia: Vignetting](https://en.wikipedia.org/wiki/Vignetting)). No standard formula exists for a "vignette strength", so the recipe below is a reasonable design rather than a specification. Here it is, step by step.

Loop `for y`, then `for x`, with `i = y*w + x`. You need x and y, so a flat range-for won't do. Compute the center *once*, outside the loops, as floats: `cx = (w-1)/2.0` and `cy = (h-1)/2.0`. For each pixel, `dx = x - cx` and `dy = y - cy`. Normalize the distance to 0..1 by dividing `sqrt(dx*dx + dy*dy)` by the corner distance `sqrt(cx*cx + cy*cy)`, which you also compute once outside the loops. Now turn the normalized distance n into a brightness factor f between 0 and 1. A linear falloff is `1 − s·n`. A quadratic falloff, `1 − s·n²`, is gentler near the middle. For the nicest look, use `1 − s·smoothstep(inner, outer, n)`, where smoothstep is x²(3 − 2x) after rescaling n to [0,1] and clamping it there ([Wikipedia: Smoothstep](https://en.wikipedia.org/wiki/Smoothstep)). With inner ≈ 0.4 the middle of the image stays completely untouched. Your `int strength` maps naturally to `s = strength / 100.0`, which should be floating-point division again. Clamp s to 0..1 so f can never go negative. Finally, multiply each channel by f and round. f is never above 1, so the result can't overflow, but rounding avoids a slight extra darkening from truncation. For a non-square image, divide dx by cx and dy by cy before taking the length. That gives an elliptical vignette that follows the image's shape, but the corners then reach about 1.41, so clamp n to 1.

**Self-check:** whatever the strength, the center pixel must be unchanged. With strength 100 and the linear falloff, a corner pixel should become black. And with strength 0, the whole image must come back identical.

## Neighborhood filters all reduce to one loop with a kernel

### What a kernel is and why its weights sum to 1 or 0

A **kernel** is a small grid of weights. To produce one output pixel, center the grid on that pixel. Multiply each neighbor by the weight sitting on top of it, and add up the products ([Setosa: Image Kernels](https://setosa.io/ev/image-kernels/)). **The sum of the weights decides the overall brightness.** A sum of 1 keeps the image as bright as before. A sum above 1 brightens it and a sum below 1 darkens it. A sum of 0 leaves only the edges, so the image comes out very dark ([Lode's Image Filtering tutorial](https://lodev.org/cgtutor/filtering.html)). Strictly speaking, true convolution flips the kernel ([Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))). For symmetric kernels such as blur and sharpen, the flip makes no difference. For emboss, it just mirrors which side the light appears to come from.

| Kernel | Values (rows separated by /) | Sum | Effect |
|---|---|---|---|
| Identity | 0 0 0 / 0 1 0 / 0 0 0 | 1 | no change (great first test) |
| Box blur | (1/9) × all ones | 1 | plain average |
| Gaussian 3x3 | (1/16) × 1 2 1 / 2 4 2 / 1 2 1 | 1 | softer, rounder blur |
| Sharpen | 0 −1 0 / −1 5 −1 / 0 −1 0 | 1 | crisper edges |
| Strong sharpen | −1 −1 −1 / −1 9 −1 / −1 −1 −1 | 1 | stronger, noisier |
| Edge detect | −1 −1 −1 / −1 8 −1 / −1 −1 −1 | 0 | outlines only |
| Emboss | −2 −1 0 / −1 1 1 / 0 1 2 | 1 | relief, lit from a corner |

Sources: identity, box, Gaussian, sharpen and edge from [Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing)); strong sharpen from [Lode's tutorial](https://lodev.org/cgtutor/filtering.html); emboss from [Wikipedia](https://en.wikipedia.org/wiki/Kernel_(image_processing)) and [Rosetta Code](https://rosettacode.org/wiki/Image_convolution).

A **general 3x3 convolution** function is worth writing once, because sharpen, edge detect, emboss and the small Gaussian then become one-line calls that just pass in a different kernel. In pseudocode it looks like this:

```
make out the same size as p
for y in 0..h-1, for x in 0..w-1:
    sumR = sumG = sumB = 0                 // int or float, never unsigned char
    for ky in -1..1, for kx in -1..1:
        sx = clamp x+kx into 0..w-1;  sy = clamp y+ky into 0..h-1
        weight = k[ky+1][kx+1]
        add weight * p[sy*w+sx].r to sumR   (same for g, b)
    out[y*w+x] = each sum rounded, then clamped to 0..255
replace p with out
```

There are three rules hidden in that sketch. The first is the **separate output buffer**. If you write into `p` while still reading from it, the pixels above and to the left have already been filtered when you read them, so the result smears toward the bottom-right. Lode's tutorial always reads from one image and writes to another for this reason ([Lode's tutorial](https://lodev.org/cgtutor/filtering.html)). Your `applyChannelShift` already uses this pattern. The second is **wide sums**. A 3x3 sum of 255s is 2295, and sharpen sums can go negative, so an `unsigned char` accumulator would silently wrap around. The third is the **cheap hand-back**. At the end, `p.swap(out)` or `p = std::move(out)` hands over the finished buffer without copying it. `p = out` works too, but it copies every pixel for no reason. For integer kernels such as the Gaussian /16, add up the integer products and divide once at the end, as `(sum + 8) / 16` for rounding.

**Self-check:** run the identity kernel. The output must match the input byte for byte. If it doesn't, the bug is in your loops or indexing, not in your filter.

### Box blur: naive first, then separable, then running sum

A box blur sets each pixel to the **plain average of the (2r+1)×(2r+1) square around it** ([Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)). Your `applyBlur` TODOs already describe the naive version with clamped neighbors. Finish the outer loop, add up the box, clamp coordinates into the image, divide by the number of pixels in the box, and write into `out`. The interesting design decision is what to do at the **edges**, where the box sticks out of the image. Wikipedia lists several conventions ([Wikipedia: Kernel (image processing)](https://en.wikipedia.org/wiki/Kernel_(image_processing))). *Extend/clamp* repeats the border pixel and is what your TODO describes. *Mirror* reads as far inside the edge as the box sticks out. *Wrap* reads from the opposite side. *Constant* treats outside pixels as black. *Kernel crop* ignores outside pixels and divides by however many were actually counted. Setosa's demo uses black ([Setosa](https://setosa.io/ev/image-kernels/)), and Lode's tutorial uses wrap because a modulo makes it easy ([Lode's tutorial](https://lodev.org/cgtutor/filtering.html)). For a blur, clamp and "count only valid pixels" look the most natural. Black darkens the borders into an accidental vignette, and wrap bleeds sky color into the bottom row. Trying all of them is a good experiment.

The naive version does (2r+1)² reads per pixel: 121 for r = 5 and 441 for r = 10. The cost grows with r². The first speed-up is **separability**: "the box blur is a separable filter", so blurring every row and then blurring every column of that result gives exactly the same 2D average. The cost drops from O(r²) to O(r) per pixel ([Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)). On an 800×200 test image, Ivan Kutskir measured **586 ms falling to 230 ms at r = 5, and 2437 ms to 435 ms at r = 10** ([Ivan Kutskir, Fastest Gaussian Blur](https://blog.ivank.net/fastest-gaussian-blur.html)). You need one temporary buffer: rows go from `p` into `tmp`, and columns go from `tmp` back into the output.

The second speed-up is the **running sum**. Neighboring windows in a row share every pixel except two, so instead of adding up the whole window again you "re-use the previous sum", subtracting the pixel that leaves and adding the one that enters ([Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)). The cost per pixel then no longer depends on r. Kutskir's version ran in **32 ms at r = 5 and 34 ms at r = 10** ([Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)). The beginner-friendly form for one row, counting only valid pixels, is:

```
sum = 0; count = 0
for i in 0..min(r, w-1): sum += row[i]; count++     // window for x = 0 is [0..r]
for x in 0..w-1:
    out[x] = sum / count  (rounded)
    if x+r+1 < w:  sum += row[x+r+1]; count++         // pixel entering on the right
    if x-r   >= 0: sum -= row[x-r];   count--         // pixel leaving on the left
```

Keep separate sums for r, g and b, run this on every row, then on every column. A related idea is the **summed-area table**. Build it once with I(x,y) = i(x,y) + I(x,y−1) + I(x−1,y) − I(x−1,y−1), and afterwards the sum of any rectangle costs "exactly four array references regardless of the area size" ([Wikipedia: Summed-area table](https://en.wikipedia.org/wiki/Summed-area_table)). If you build one, watch the integer size. For a 4000×3000 image the total can reach about 3.06 billion, which overflows a 32-bit `int`, so use `uint32_t` or `int64_t`.

**Self-check:** a solid-color image must come out unchanged for any r. A single white pixel on black with r = 1 should become a 3×3 patch of about 28 (255/9). The naive, separable and running-sum versions must produce identical output, so compare them pixel by pixel.

### Gaussian blur is a bell-curve-weighted box, or three boxes in a row

A Gaussian blur weights neighbors by e^(−x²/(2σ²)), so nearby pixels count more than distant ones. It is separable just like the box blur ([Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)). Pixels more than 3σ away "have a small enough influence" to ignore, so a kernel radius of about ⌈3σ⌉ is enough ([Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)). To build the 1D kernel, compute the weight for every offset from −R to R, then **divide each weight by the total**. If you skip that step, the rounded weights won't add up to 1 and the image brightens or darkens. You can leave out the 1/(√(2π)σ) constant, because the normalization cancels it anyway. Apply the kernel horizontally, then vertically. The 3x3 Gaussian in the table above is just (1 2 1)/4 applied in both directions.

The clever shortcut: by the central limit theorem, "repeated application of a box blur will approximate a Gaussian blur" ([Wikipedia: Box blur](https://en.wikipedia.org/wiki/Box_blur)). Kutskir's `boxesForGauss` picks three box widths whose combined spread matches σ. Its ideal width is √(12σ²/n + 1), and the result differs from a true Gaussian by an average of **0.04% per pixel**. The same article puts Photoshop at 0.09% ([Ivan Kutskir](https://blog.ivank.net/fastest-gaussian-blur.html)). The approximation is rougher for small σ (below about 2) ([stbiFastGaussianBlur](https://github.com/ImageProcessing-ElectronicPublications/stbiFastGaussianBlur)). Once your running-sum `applyBlur` works, `applyGaussian(p,w,h,sigma)` can be little more than three calls to it. That is a nice payoff for having made the box blur fast.

**Self-check:** blurring twice equals one blur with radius √(a² + b²). Blurs of 6 and 8 should look like one blur of 10 ([Wikipedia: Gaussian blur](https://en.wikipedia.org/wiki/Gaussian_blur)).

### Sharpen and unsharp mask are the same idea at two sizes

**Unsharp masking** works in three steps: blur a copy, subtract the blur from the original to get the "detail", and add some of that detail back. Written as a formula, **sharpened = original + amount × (original − blurred)** ([Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)). Each of the three controls has a visible effect. *Amount* sets how much the edges overshoot. *Radius* sets how wide an edge counts; large radii produce halos, faint light rims around objects. *Threshold* skips pixels whose detail is tiny, so smooth skies and skin don't turn speckled. Typical starting values are a radius of 0.5–2 px and an amount of 50–150% ([Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking); [GIMP docs](https://docs.gimp.org/2.10/en/gimp-filter-unsharp-mask.html)).

Your `applySharpen(p,w,h)` has no parameters, so start with the fixed 3x3 kernel 0 −1 0 / −1 5 −1 / 0 −1 0. Wikipedia shows it is exactly the unsharp-mask formula using a tiny plus-shaped blur and an amount of 5 ([Wikipedia: Unsharp masking](https://en.wikipedia.org/wiki/Unsharp_masking)). Per pixel it reads as **5·center − north − south − east − west**. On a flat area that gives 5C − 4C = C, so nothing changes. That is why its weights must add up to 1. Near an edge the sum can be hugely negative or far above 255. Those overshoots, clamped to black or white, are what make the edge look crisp. Once `applyBlur` works, a parameterized unsharp mask is easy. Blur a copy, then for each channel compute `diff = int(orig) − int(blurred)`. If `abs(diff)` is below the threshold, keep the original; otherwise use `orig + amount·diff`, clamped.

**Self-check:** a center of 10 with four neighbors of 200 gives 5·10 − 800 = −750, which clamps to 0. A center of 250 with neighbors of 0 gives 1250, which clamps to 255. A flat image must come out unchanged.

## Glitch effects are controlled copying mistakes

### Slice shift fills your `applyGlitch` stub

Your TODOs already describe the classic slice glitch. Pick a few random horizontal bands, give each band its own random horizontal offset, and copy each of its rows shifted by that offset. Read from `p` and write to `out`. **Start `out` as a full copy of `p`**, so rows you don't touch are already correct. Here is a sketch:

```
if amount <= 0: return                         // nothing to do
out = copy of p
numBands = 1 + amount/10;  maxShift = max(1, w*amount/400);  maxBandH = max(1, h/20)
repeat numBands times:
    startY = rand(0, h-1);  bandH = rand(1, maxBandH);  offset = rand(-maxShift, maxShift)
    for each row y in the band (stop at h):
        for x in 0..w-1:
            srcX = x - offset, wrapped:  ((srcX % w) + w) % w
            out[y*w+x] = p[y*w+srcX]
replace p with out
```

These scaling numbers are suggestions, not a standard. Scaling the shift by `w` makes the effect look similar on small and large images. The `((a % w) + w) % w` trick is needed because in C++ `%` of a negative number stays negative. Without it, a negative srcX indexes outside the array. A row is one contiguous run of memory, so a wrapped shift can also be done with `std::rotate` on that row's range. For a right rotation by k, the middle iterator is `end − k` ([cppreference: std::rotate](https://en.cppreference.com/w/cpp/algorithm/rotate)). Bands are allowed to overlap. Because you always read from `p`, every band is a shift of the *original* image. If you'd rather clamp srcX instead of wrapping, you get a smeared edge pixel instead, which is a different look.

**Self-check:** with wrap-around, a slice shift only rearranges pixels within rows, so the image's color histogram must not change. And with a fixed seed you should get the same glitch on every run, which is the same lesson as `srand(1)`.

### Per-band channel offsets upgrade your existing RGB split

Real **chromatic aberration** happens because a lens focuses each color at a slightly different point, which leaves colored fringes along edges between bright and dark areas. The sideways ("lateral") kind "can be corrected in post-processing by scaling the color channels radially" ([Wikipedia: Chromatic aberration](https://en.wikipedia.org/wiki/Chromatic_aberration)). Your `applyChannelShift` already fakes this across the whole image. There are two easy upgrades. The first combines it with the slice glitch: inside each random band, read red from `x − dxR` and blue from `x − dxB`, using small random offsets, and leave green in place. The second reverses the correction trick to *create* lens-like fringes. Sample red from a point slightly farther out from the center, (cx + (x−cx)(1+s), cy + (y−cy)(1+s)), and sample blue slightly farther in, using (1−s). Round and clamp those coordinates before reading.

### Pixel sorting means sorting runs, not whole rows

Kim Asendorf's original Processing sketch, ASDFPixelSort, finds **intervals**: runs of neighboring pixels that pass a test such as "brightness above 127". It sorts only the pixels inside each interval, processes all columns first and then all rows, and has four modes: white, black, bright and dark ([ASDFPixelSort source](https://raw.githubusercontent.com/kimasendorf/ASDFPixelSort/master/ASDFPixelSort.pde)). Satyarth Mishra Sharma's popular Python `pixelsort` uses lightness bounds that default to 0.25 and 0.8. It can sort by lightness, hue, saturation, intensity or minimum channel, and it can leave a random share of intervals unsorted ([github.com/satyarth/pixelsort](https://github.com/satyarth/pixelsort)). For one row, the algorithm is:

```
x = 0
while x < w:
    skip pixels where luma is outside [lo, hi]      -> start
    advance while luma is inside [lo, hi]           -> end   ([start, end) is one interval)
    if end - start > 1: sort that sub-range of the row by luma
```

A row is contiguous, so you can call `std::sort` directly on `p.begin() + y*w + start` through `p.begin() + y*w + end`, passing a lambda that compares `luma(a) < luma(b)`. Here your grayscale helper earns its keep. Unlike the slice shift, pixel sorting can work **in place**, because each interval reads and writes only its own pixels. Columns aren't contiguous, so copy a column run into a small temporary vector, sort that, and copy it back. Your `amount` could set the width of the lo..hi window: a wider window gives longer runs and more dramatic streaks.

**Self-check:** sorting an already-sorted image a second time must change nothing. Swap the comparator to `>` and the streaks should run dark-to-bright instead.

### Databending corrupts the file, not the pixels

Databending means editing a file's raw bytes, or pushing them through software meant for another format, and letting the decoder misread them ([Wikipedia: Databending](https://en.wikipedia.org/wiki/Databending)). With JPEG, the headers must stay intact. Compressed image data begins right after the **SOS marker (FF DA)**. Any FF byte inside that data is followed by a stuffed 00, so it can't be mistaken for a marker, and restart markers (FF D0–D7) help a decoder recover from damage ([Wikipedia: JPEG](https://en.wikipedia.org/wiki/JPEG)). The safe recipe has six steps. Read the .jpg into a `std::vector<unsigned char>` in binary mode. Find FF DA and skip its header. Find the final FF D9. Overwrite a few random bytes in between, skipping any byte that is FF or follows an FF, and never writing FF yourself. Decode with `stbi_load_from_memory`. Save the result as PNG, as glitch tools like jpglitch also do for stability ([github.com/Kareeeeem/jpglitch](https://github.com/Kareeeeem/jpglitch)). Expect failures: stb_image returns NULL on "corrupt or invalid" data, and `stbi_failure_reason()` gives a short reason ([stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)). Always check for NULL and retry with fewer changed bytes. Never overwrite your original file. Compressed data is decoded as one continuous bit stream, so one bad byte can recolor everything after it, up to the next restart marker. If you want that look with no file risk, shuffling 8×8 or 16×16 blocks imitates JPEG's block structure in pure pixel code ([Wikipedia: JPEG](https://en.wikipedia.org/wiki/JPEG)).

## Conclusion

The thread running through every filter here is **where the numbers live while you compute them**. In-range pixel values are stored in `unsigned char`, but every intermediate value has to live in `int` or `float`. Every neighborhood filter needs its own output buffer, and every result must be clamped before it is narrowed back to a byte. The clamp bug, sepia's overflow, sharpen's negative sums and the blur's in-place smear are all the same mistake in different forms, so fixing `clamp` first pays off in every filter after it. The project also builds on itself in a natural way. The `luma` helper from grayscale feeds threshold and pixel sorting. The 3x3 convolution covers sharpen, edge detect and emboss. A fast box blur becomes a Gaussian when run three times, and with one subtraction it becomes an unsharp mask.

For a self-taught project the best testing habit is cheap and strict. For every filter, know the answer for white, black, a flat color, the identity case, and "amount = 0" before you run it. Wherever you build a second, faster version (LUT contrast, separable or running-sum blur), require it to match the slow version pixel for pixel. Those checks catch most of the bugs described in this guide.
