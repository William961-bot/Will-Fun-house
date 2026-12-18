# Glitch-art / databending effects in plain C++ on an RGB pixel buffer

Context: the image is `std::vector<Pixel>` with `struct Pixel { unsigned char r,g,b; }`, stored row-major, so `index = y*w + x`. The stub in `learn.cpp` (line ~177) is `void applyGlitch(std::vector<Pixel>& p, int w, int h, int amount)`. Its TODOs say to pick random rows or columns, shift whole slices left or right by a small random offset, read from the original `p`, and write to `out[]`. The project already has `applyChannelShift` (RGB split) and `applyNoise`. `applyNoise` uses `rand() % 100`.

## 1. Row/slice displacement (the applyGlitch stub) and random numbers

### Takeaway
A "slice glitch" picks a few random horizontal bands (a start row plus a height), picks one random horizontal offset per band, and copies each row of the band shifted by that offset. Read from the original image and write to a copy so the shifts don't feed into each other. For random numbers, use `std::mt19937` with `std::uniform_int_distribution` instead of `rand() % n`. It is better quality, it can be seeded for repeatable results, and its range is exactly `[a, b]`.

### Cited Findings
- `std::uniform_int_distribution<>(a, b)` produces integers on the **closed** interval [a, b] (both ends included), each with probability 1/(b−a+1). The canonical usage is `std::random_device rd; std::mt19937 gen(rd()); std::uniform_int_distribution<> distrib(1, 6); distrib(gen);` — [cppreference: uniform_int_distribution](https://en.cppreference.com/w/cpp/numeric/random/uniform_int_distribution)
- `rand()` gives "no guarantees as to the quality of the random sequence produced". Some implementations had "serious shortcomings in the randomness, distribution and period", and in one known case the low-order bit simply alternated between 1 and 0. It is "not guaranteed to be thread-safe". cppreference's own example warns that `1+rand()%6` "is biased" and shows a rejection-loop workaround — [cppreference: rand](https://en.cppreference.com/w/c/numeric/random/rand)
- `std::rotate(first, middle, last)` is a left rotation: the element at `middle` becomes the first element, and `[first, middle)` moves to the end with its order preserved. It does at most `distance(first,last)` swaps. Right-rotate by k: `std::rotate(begin, end - k, end)`. Left-rotate by k: `std::rotate(begin, begin + k, end)`. Example: {1,2,3,4,5} becomes 3 4 5 1 2 (left 2) or 4 5 1 2 3 (right 2) — [cppreference: std::rotate](https://en.cppreference.com/w/cpp/algorithm/rotate)

### Algorithm (pseudocode, beginner-level)
```
applyGlitch(p, w, h, amount):            // amount 0..100
    out = p                               // start as a copy: untouched rows stay correct
    static std::mt19937 rng(seed)         // seed = fixed number (repeatable) or std::random_device{}()
    numBands  = 1 + amount / 10           // e.g. amount 50 -> 6 bands
    maxShift  = max(1, w * amount / 400)  // e.g. amount 50, w 800 -> 100 px
    maxBandH  = max(1, h / 20)

    repeat numBands times:
        startY = uniform_int(0, h-1)
        bandH  = uniform_int(1, maxBandH)
        offset = uniform_int(-maxShift, maxShift)
        for y in startY .. min(startY+bandH, h) - 1:
            for x in 0 .. w-1:
                srcX = x - offset
                // choose ONE edge policy:
                //   wrap:  srcX = ((srcX % w) + w) % w      (the "+w" fixes negative %)
                //   clamp: srcX = clamp(srcX, 0, w-1)        (smears edge pixel)
                //   fill:  if srcX out of range -> out[y*w+x] = black/any colour; continue
                out[y*w + x] = p[y*w + srcX]      // READ p, WRITE out
    p = out   (or p.swap(out))
```
- Alternative to the inner x-loop when wrapping: copy the row into `out`, then use `std::rotate` on `out.begin()+y*w` through `out.begin()+y*w+w`, with `middle` = `begin + ((-offset % w + w) % w)` (cppreference above). This works because one row is a contiguous range in row-major order.
- Column variant: same idea with x and y swapped (choose `startX`, `bandW`, a vertical offset, then `index = srcY*w + x`). Columns are not contiguous in row-major memory, so use the index loop rather than `std::rotate`.
- Why read from `p` and write to `out`: if you shift in place, pixels you already moved get read again, so you get smeared or duplicated data instead of a clean displacement. This is the same reason the project's `applyChannelShift` builds a separate `out` vector (seen in learn.cpp).

### Inferences
- `amount` can map to band count, max band height, max offset, or all three. Scale offsets by `w` so the effect looks similar on small and large images.
- Overlapping bands are fine. A later band simply overwrites an earlier one in `out`. Because reads always come from `p`, every band is a shift of the *original* image.
- Seeding with a fixed number such as `std::mt19937 rng(12345)` gives the same glitch every run, which is great for debugging. Seeding from `std::random_device{}()` gives a different glitch each time. Make the engine `static` or pass it in, so you don't re-seed on every call.
- Negative `%` in C++ keeps the sign of the left operand, which is why the `((a % w) + w) % w` idiom is needed for wrap-around. This is standard C++ behaviour (C++11 and later), but I did not fetch a page that confirms it.
- Typical "datamosh-looking" result: mostly small offsets with an occasional large one. One way to get this is to square a uniform 0..1 value before scaling (a beginner-friendly skew).

### Gaps
- I found no authoritative source for "standard" glitch parameter ranges. The numbers above (bands = 1 + amount/10, etc.) are illustrative suggestions, not sourced.

## 2. Pixel sorting (Kim Asendorf ASDFPixelSort; satyarth pixelsort)

### Takeaway
Pixel sorting splits each row (and/or column) into **intervals**: runs of consecutive pixels that pass a threshold test (for example "brightness above X"). Then it sorts the pixels *inside each interval* by a key (brightness, hue, etc.) and writes them back. Asendorf's original Processing sketch runs a column pass and then a row pass. In C++, the sort step is `std::sort` on a temporary vector with a luminance comparator.

### Cited Findings
- ASDFPixelSort has 4 modes, selected by `int mode`: 0 = white, 1 = black, 2 = bright, 3 = dark — [ASDFPixelSort source](https://raw.githubusercontent.com/kimasendorf/ASDFPixelSort/master/ASDFPixelSort.pde) (repo: [github.com/kimasendorf/ASDFPixelSort](https://github.com/kimasendorf/ASDFPixelSort))
- Thresholds: `brightValue = 127` and `darkValue = 223` are compared against Processing's `brightness()` (0–255). `whiteValue = -12345678` and `blackValue = -3456789` are compared against the raw signed 32-bit ARGB colour int, not against brightness — [ASDFPixelSort source](https://raw.githubusercontent.com/kimasendorf/ASDFPixelSort/master/ASDFPixelSort.pde)
- Interval finding: a `getFirstNone…` function scans forward to the first pixel that qualifies (−1 if none). A `getNext…` function scans forward from there and returns the last index of the run, or `width-1`/`height-1` at the edge. Run conditions: white = pixel > whiteValue, black = pixel < blackValue, bright = brightness > 127, dark = brightness < 223 — [ASDFPixelSort source](https://raw.githubusercontent.com/kimasendorf/ASDFPixelSort/master/ASDFPixelSort.pde)
- Sorting: the run is copied into an array, sorted with Processing's `sort()`, written back, and scanning resumes at `xEnd+1`. Notably, this sorts by the **raw integer colour value**, not by brightness, even in the bright/dark modes. Order: all columns first, then all rows. A `loops` variable only delays saving, because the counters never reset — [ASDFPixelSort source](https://raw.githubusercontent.com/kimasendorf/ASDFPixelSort/master/ASDFPixelSort.pde)
- Satyarth Mishra Sharma's explanation: each row or column is split into intervals bounded by pixels that are too light or too dark (outside a lightness threshold), then sorted "with respect to some property, say, lightness". Asendorf's code does a vertical and a horizontal pass — [satyarth.me: Pixel sorting](http://satyarth.me/articles/pixel-sorting/)
- satyarth/pixelsort (Python) options: interval functions `threshold` (default; sort pixels whose lightness is between lower and upper thresholds), `edges`, `random`, `waves`, `file`, `file-edges`, `none` (whole rows). Sort keys: `lightness` (default, HSL), `hue`, `saturation`, `intensity` (R+G+B), `minimum` (min channel). Lower threshold `-t` defaults to 0.25 and upper `-u` to 0.8 (range 0–1). Angle `-a` defaults to 0 (horizontal). Randomness `-r` is the % of intervals left unsorted (default 0) — [github.com/satyarth/pixelsort](https://github.com/satyarth/pixelsort)
- Brightness/luma formula for the sort key: Rec. 601 Y′ = 0.299R′ + 0.587G′ + 0.114B′, Rec. 709 Y′ = 0.2126R′ + 0.7152G′ + 0.0722B′. These are applied to gamma-encoded values, so luma is not exactly physical luminance — [Wikipedia: Luma (video)](https://en.wikipedia.org/wiki/Luma_(video))

### Algorithm (C++17 pseudocode, row pass)
```
luma(px) = 0.299*px.r + 0.587*px.g + 0.114*px.b     // 0..255
inInterval(px) = luma(px) >= lo && luma(px) <= hi    // e.g. lo=64 (0.25*255), hi=204 (0.8*255)

for y in 0..h-1:
    x = 0
    while x < w:
        while x < w && !inInterval(p[y*w+x]): x++    // skip boundary pixels
        start = x
        while x < w && inInterval(p[y*w+x]): x++     // extend run
        end = x                                       // [start, end) is the interval
        if end - start > 1:
            std::sort(p.begin()+y*w+start, p.begin()+y*w+end,
                      [](const Pixel& a, const Pixel& b){ return luma(a) < luma(b); });
```
- A row is contiguous in row-major memory, so you can `std::sort` the sub-range of `p` directly, with no temporary array.
- Column pass: columns are not contiguous. Copy `p[y*w+x]` for y in the run into a small `std::vector<Pixel> tmp`, sort `tmp`, and copy it back.
- Pixel sorting naturally works in place, because each interval only reads and writes its own pixels. A separate `out` is not needed (unlike the slice shift).
- Variations: reverse the comparator (`>`) for dark-to-bright. Sort by hue (convert to HSV) or by `r+g+b` (satyarth's "intensity"). Randomly skip some intervals (satyarth `-r`). Cap the interval length at a random max for streakier results. Use `std::stable_sort` if you want equal-brightness pixels to keep their order.

### Inferences
- `amount` could control the threshold window width (wider window = longer runs = more dramatic streaks), or the fraction of intervals sorted.
- Faithful "Asendorf-style" output sorts columns then rows. Using only one direction gives the classic horizontal or vertical "melting" look.
- Sorting by raw packed integer (as Asendorf did) effectively sorts mainly by red, then green, then blue, given ARGB layout. Sorting by luma is more intuitive for beginners. This is my reading of the integer layout, not a statement found in a source.

### Gaps
- I did not verify whether newer commits of ASDFPixelSort changed the threshold constants. The values above come from the master branch fetched on 2026-12-17.
- No source found for performance numbers. For typical images (a few megapixels), per-interval `std::sort` should be fast, but this is unmeasured.

## 3. Channel offset / chromatic aberration variants

### Takeaway
Real chromatic aberration is a lens defect that produces coloured fringes at dark/bright edges. The digital "RGB split" imitates it by sampling the R, G and B channels from slightly different positions. The glitch variants apply different channel offsets per band, or vertically, or scale them radially from the centre.

### Cited Findings
- Chromatic aberration is a lens failure to focus all colours to the same point, because refractive index varies with wavelength. It shows up as colour "fringes" along boundaries between dark and bright areas. It comes in two types: axial/longitudinal (focus distance differs per colour) and transverse/lateral (magnification differs per colour). Lateral CA "can be corrected in post-processing by scaling the color channels radially" — [Wikipedia: Chromatic aberration](https://en.wikipedia.org/wiki/Chromatic_aberration)

### Algorithm variants (pseudocode)
```
// Per-band channel shift (combine with slice glitch):
for each random band [y0, y1):
    dxR = rand(-k,k); dxB = rand(-k,k)
    for y in band, x in 0..w-1:
        out.r = p[y*w + wrap(x-dxR)].r
        out.g = p[y*w + x].g
        out.b = p[y*w + wrap(x-dxB)].b

// Vertical shift: same, but offset the row: p[wrap(y-dyR)*w + x].r

// Radial ("lens-like") CA, imitating lateral CA by scaling channels about centre:
cx=w/2, cy=h/2, s = amount*0.0005
srcR = (cx + (x-cx)*(1+s), cy + (y-cy)*(1+s))   // red sampled slightly outward
srcB = (cx + (x-cx)*(1-s), cy + (y-cy)*(1-s))   // blue slightly inward
round + clamp coordinates, then read channels
```

### Inferences
- The project's existing `applyChannelShift(p,w,h,rShift,gShift,bShift)` already does the global horizontal version. The per-band version is the natural "glitchier" upgrade. It reuses the same read-from-`p`, write-to-`out` pattern.
- Radial scaling mirrors how lateral CA is *corrected* (scaling channels radially, per Wikipedia), applied in reverse to *create* it.

### Gaps
- I found no authoritative tutorial with standard offset values for "RGB split". The values are aesthetic choices.

## 4. Other simple glitches: scanlines, block shuffling, posterize, interlacing

### Takeaway
These are each a few lines of loop code. Block shuffling imitates JPEG's 8×8 / 16×16 block structure. That is the "macroblock" look that compression-artifact artists like Rosa Menkman work with.

### Cited Findings
- JPEG splits each channel into 8×8 blocks. A Minimum Coded Unit (MCU) is 8×8 with no subsampling, 16×8 for 4:2:2, or most commonly 16×16 for 4:2:0. Each block is DCT-transformed: one DC coefficient plus 63 AC coefficients — [Wikipedia: JPEG](https://en.wikipedia.org/wiki/JPEG)
- Menkman's work uses compression artifacts, especially the DCT blocks found in formats like JPEG and MP3 — [Wikipedia: Glitch art](https://en.wikipedia.org/wiki/Glitch_art)

### Algorithms (pseudocode; derived by me, not from a single source)
```
// Scanlines: darken every Nth row
for y with y % N == 0 (N=2..4): for x: px.r = px.r * 0.5 (same for g, b)

// Interlacing / field offset: shift odd rows by k pixels (read p, write out)
for y odd: out[y*w+x] = p[y*w + wrap(x+k)]
// or: duplicate even rows into odd rows ("line doubling"): out[y*w+x] = p[(y&~1)*w+x]

// Block shuffle (macroblock corruption), B = 8 or 16:
repeat amount times:
    pick random block A (bx1,by1) and block B (bx2,by2), both aligned to multiples of B
    copy block B's pixels from p into block A's position in out
    (optional: tint, or fill with block's average colour = "smeared macroblock")
handle edge blocks: clip copies to w,h

// Posterize / colour quantization to L levels per channel (L>=2):
step = 255.0 / (L-1)
c' = round(round(c / step) * step)          // e.g. L=4 -> values 0,85,170,255
// bit-crush alternative: c' = c & mask, e.g. mask 0xE0 keeps 3 bits (8 levels)
```

### Inferences
- Aligning blocks to 8 or 16 pixels makes the result read as "compression damage", because it matches JPEG's real block/MCU sizes (Wikipedia: JPEG).
- Posterize plus slice shift plus per-band RGB split together gives the most "VHS/datamosh" look for little code.

### Gaps
- No primary source was fetched for scanline/interlacing formulas. They are standard image-processing idioms and are presented here as unsourced suggestions.

## 5. Databending (corrupting JPEG bytes and re-decoding)

### Takeaway
Databending means editing a file's raw bytes (for example with a hex editor, or by opening it in an audio editor) and letting the decoder misinterpret them. With JPEG you must leave the headers alone and only damage the entropy-coded scan data after the SOS marker. Otherwise the decoder (including stb_image) will usually reject the file outright and return NULL. Corrupted files are effectively malformed input, so decode them only with error checks, and don't treat them as trusted.

### Cited Findings
- Databending is manipulating a media file using software designed for a different format. Techniques include hex editing (Michael Betancourt's protocol), applying audio effects to image data (echo duplicates parts of a photo, because waveform data maps onto rows of pixels top-to-bottom), and the "WordPad effect" (saving raw image data as RTF). The term derives from circuit bending — [Wikipedia: Databending](https://en.wikipedia.org/wiki/Databending)
- JPEG markers: SOI FF D8, SOF0 FF C0 (baseline), SOF2 FF C2 (progressive), DHT FF C4 (Huffman tables), DQT FF DB (quantization tables), SOS FF DA (start of scan; entropy-coded data follows immediately), RSTn FF D0–D7, EOI FF D9. Marker payloads have a 2-byte length that counts itself. Inside entropy-coded data, an FF byte is followed by a stuffed 00 so it never looks like a marker. Restart markers reset predictors and let decoders recover from corruption — [Wikipedia: JPEG](https://en.wikipedia.org/wiki/JPEG)
- Glitch-tool practice: locate SOS (FFDA), skip its length-prefixed header, and only overwrite bytes in the scan data. Respect FF00 stuffing. Spread N overwritten bytes evenly to avoid "glitch on top and rest of image has bad colors". Damaged headers break decoding — [github.com/prayerslayer/glitch](https://github.com/prayerslayer/glitch) (via search summary; not fetched directly)
- Unstable/glitched JPEGs render differently on different platforms and browsers — summary of [dbbd.sg: JPEG glitch generators](https://dbbd.sg/blog/2012/02/jpeg-glitch-generators/) and related repos (search result summary, not fetched directly)
- jpglitch (Python) exposes `amount` (the hex value written), `seed` (where overwriting starts) and `iterations` (how many overwrites). By default it saves output as PNG "for stability across platforms" and is based on the JS glitch-canvas — [github.com/Kareeeeem/jpglitch](https://github.com/Kareeeeem/jpglitch)
- stb_image: loaders return NULL if the image is "corrupt or invalid". `stbi_failure_reason()` gives a short reason. JPEG error strings include "bad huffman code", "bad code lengths", "bad delta", "can't merge dc and ac" (all "Corrupt JPEG"). It doesn't support 12-bit or arithmetic-coded JPEGs. The header has a SECURITY NOTE recommending Wuffs where security matters, and `STBI_MAX_DIMENSIONS` exists to "prevent denial-of-service attacks on untrusted data" — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)

### Step-by-step (conceptual)
```
bytes = read whole .jpg into std::vector<unsigned char>   (binary mode)
find i = index of FF DA (SOS); skip the 2-byte length + header -> scanStart
find scanEnd = last FF D9 (EOI)
repeat amount times:
    k = uniform_int(scanStart, scanEnd-1)
    if bytes[k]==0xFF or bytes[k-1]==0xFF: skip   // don't create/destroy markers or stuffing
    bytes[k] = random byte (avoid 0xFF)
data = stbi_load_from_memory(bytes.data(), bytes.size(), &w,&h,&n,3)
if data == NULL: print stbi_failure_reason(); retry with fewer/other bytes
else convert to std::vector<Pixel>, stbi_image_free(data)
```
- Never overwrite the user's original file. Work on an in-memory copy, and save the result as PNG.

### Inferences
- Why stb_image may fail when another viewer "shows something": libjpeg-style decoders often warn and keep going, while stb_image returns NULL on many structural errors (per its "corrupt" error paths). Expect a higher failure rate and plan to retry. This comparison is an inference, not tested.
- Byte corruption in Huffman-coded data shifts the bit alignment, so everything after the damaged byte up to the next restart marker (if any) decodes wrongly. That is why one bad byte can recolour the whole rest of the image (consistent with the "rest of image has bad colors" note and Wikipedia's RST description).
- Safety: the main risks are a decoder crash or huge allocation on malformed input. Mitigations: check the return value, set `STBI_MAX_DIMENSIONS`, only feed files you generated yourself, and never run anything from corrupted bytes. It's fine for a learning project. A pure-pixel "fake databend" (block shuffle plus slice shift) gives a similar look with zero decoding risk.

### Gaps
- I did not fetch the stb_image JPEG marker-parsing section, so specific strings such as "no SOI" or "bad DQT" are unconfirmed.
- I found no measured comparison of how often stb_image vs libjpeg survives random scan-data corruption.

## 6. Notable sources and artists

### Takeaway
Key reference points: Rosa Menkman (theory, compression-artifact glitch), Kim Asendorf (pixel sorting, 2010 Processing sketch), Satyarth Mishra Sharma (popular Python pixelsort), and early net.art and precursors such as JODI and Nam June Paik.

### Cited Findings
- Glitch art uses digital or analog errors for aesthetic purposes. The term moved from mid-1990s experimental electronic music to visual art. Precursors include Len Lye's *A Colour Box* (1935), Nam June Paik's *TV Magnet* (1965), and *Digital TV Dinner* (1978). Events include GLI.TC/H (Chicago, from 2010). Listed techniques: databending, datamoshing (removing I-frames), misalignment (wrong program/codec), circuit bending, misregistration, distortion — [Wikipedia: Glitch art](https://en.wikipedia.org/wiki/Glitch_art)
- Rosa Menkman wrote the "Glitch Studies Manifesto" (2011) and *The Glitch Moment(um)* (Network Notebooks 04, Institute of Network Cultures, Amsterdam, 2011, ISBN 978-90-816021-6-7). She co-organized GLI.TC/H. The book is freely downloadable (CC BY-NC-ND 3.0, DOI 10.25969/mediarep/19296) — [Wikipedia: Glitch art](https://en.wikipedia.org/wiki/Glitch_art); [networkcultures.org](https://networkcultures.org/blog/publication/no-04-the-glitch-momentum-rosa-menkman/); [mediarep.org](https://mediarep.org/handle/doc/20472)
- Kim Asendorf: ASDFPixelSort, Processing — [github.com/kimasendorf/ASDFPixelSort](https://github.com/kimasendorf/ASDFPixelSort). Satyarth: Python pixelsort plus explainer — [github.com/satyarth/pixelsort](https://github.com/satyarth/pixelsort), [satyarth.me](http://satyarth.me/articles/pixel-sorting/)

### Inferences
- For a beginner write-up, the order with the best payoff for the effort: slice shift (fills the existing stub), then per-band RGB split (reuses existing code), then pixel sort (introduces `std::sort` plus lambdas), then block shuffle and posterize, then true JPEG databending (optional, needs file I/O and error handling).

### Gaps
- The 2010 date for ASDFPixelSort comes from the assignment brief. I did not confirm it from the repo page.
- I did not fetch the Wikipedia Glitch art page's mention of pixel sorting, and it doesn't cover pixel sorting.
