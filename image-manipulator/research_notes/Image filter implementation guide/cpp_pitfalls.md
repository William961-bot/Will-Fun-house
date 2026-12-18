# C++ pitfalls and best practices for 8-bit pixel-buffer image code (+ stb_image / stb_image_write, Makefile, toolchain)

Context assumed: beginner C++17 project, `struct Pixel { unsigned char r, g, b; };`, image stored as `std::vector<Pixel>`, filled by `memcpy` from `stbi_load(..., 3)`, a custom `int clamp(int low, int high, int v)` being called as `clamp(v, 0, 255)` (bug), loops `for (int i = 0; i < p.size(); i++)`, Makefile with a `test` target and a stray file named `test`.

---

## 1. In-place vs separate output buffer for neighborhood filters; swap/move vs copy

### Takeaway
Any filter where an output pixel depends on *neighbors* (blur, sharpen, edge detect, median) must read from an unmodified input and write to a separate output buffer; otherwise later pixels read already-filtered values and the result is smeared/biased. Afterwards, hand the result back with `p.swap(out)` or `p = std::move(out)` instead of a copy.

### Cited Findings
- No authoritative single source was fetched for this point; it is a standard property of convolution and is recorded under Inferences. (See Gaps.)

### Inferences
- **Bug pattern** (box blur written in place):
  ```cpp
  for (int y = 1; y < h - 1; ++y)
    for (int x = 1; x < w - 1; ++x) {
      int sum = 0;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          sum += p[(y + dy) * w + (x + dx)].r;   // p[(y-1)*w + ...] and p[y*w + x-1] were ALREADY blurred
      p[y * w + x].r = sum / 9;                    // writes into the buffer we are still reading from
    }
  ```
  The top and left neighbors have already been overwritten, so the blur is asymmetric (it "drags" toward the bottom-right) and gets stronger than intended.
- **Fix**: read from `p`, write to `out`:
  ```cpp
  std::vector<Pixel> out(p.size());          // or: std::vector<Pixel> out = p;  (keeps borders)
  ... sum += p[...].r; ...  out[y * w + x].r = ...;
  p.swap(out);                               // O(1): exchanges internal pointers, no pixel copy
  // or: p = std::move(out);                 // also O(1); out is left valid-but-unspecified (in practice empty)
  ```
  `p = out;` works too but copies every pixel (w*h*3 bytes) for no reason.
- Per-pixel ("point") operations that only look at the pixel itself (invert, grayscale, brightness, threshold) are safe to do in place.
- Initialising `out` as a copy of `p` (`std::vector<Pixel> out = p;`) is a simple way to make border pixels (which a 3x3 kernel skips) keep their original values instead of becoming black.

### Gaps
- Did not fetch a primary reference for the in-place convolution artifact; the above is standard practice, not a cited claim. cppreference's `std::vector::swap` / move-assignment complexity pages were not fetched (constant-time swap is well known but uncited here).

---

## 2. `unsigned char` arithmetic: promotion, wraparound, clamping, `std::clamp` argument order

### Takeaway
Arithmetic on `unsigned char` is actually done in `int` (integral promotion), so `250 + 10` is correctly `260` in the expression; the damage happens when you **store** it back into an `unsigned char`, which keeps only the value modulo 256 (`260 -> 4`). Always clamp in `int` *before* narrowing. `std::clamp` (C++17, `<algorithm>`) takes `(v, lo, hi)`; a home-made `clamp(low, high, v)` called as `clamp(v, 0, 255)` silently computes the wrong thing.

### Cited Findings
- Integral promotion: small integral types (like `char`) "may be converted to prvalues of larger integral types (such as `int`)" and "This conversion always preserves the value"; for types of rank lower than `int`, the value converts to `int` if `int` can represent all its values — this covers `unsigned char` on all mainstream platforms. — [cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)
- Conversion to an unsigned destination: "the resulting value is the smallest unsigned value equal to the source value modulo 2^n where n is the number of bits used to represent the destination type." So `unsigned char c = 260;` gives `4`, and `unsigned char c = -20;` gives `236`. — [cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)
- Conversion to a signed destination that cannot hold the value was implementation-defined before C++20 and is modulo 2^n since C++20 (distinct from signed *arithmetic* overflow, which is undefined). — [cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)
- SEI CERT INT31-C: integer conversions "must be guaranteed not to result in lost or misinterpreted data"; range-check before narrowing (for unsigned-to-narrower-unsigned only the upper bound needs checking). — [SEI CERT INT31-C](https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/rules/integers-int/int31-c)
- `std::clamp` is in `<algorithm>` since C++17: `template<class T> constexpr const T& clamp(const T& v, const T& lo, const T& hi);` Returns `lo` if `v < lo`, `hi` if `hi < v`, otherwise `v`. "If `lo` is greater than `hi`, the behavior is undefined." — [cppreference: std::clamp](https://en.cppreference.com/w/cpp/algorithm/clamp)
- `std::clamp` returns a reference; `const int& r = std::clamp(n, 0, 255);` can dangle if a temporary bound is returned — store the result by value (`int r = std::clamp(...)`). — [cppreference: std::clamp](https://en.cppreference.com/w/cpp/algorithm/clamp)

### Inferences
- **Wraparound example**:
  ```cpp
  unsigned char r = 250;
  r = r + 10;              // r + 10 is int 260; storing truncates to 260 % 256 = 4  -> bright pixel turns nearly black
  r = r - 20;              // if r was 5: int -15 -> stored as 241                   -> dark pixel turns bright
  ```
  Fix:
  ```cpp
  #include <algorithm>
  int v = p[i].r + 10;                                  // do the math in int
  p[i].r = static_cast<unsigned char>(std::clamp(v, 0, 255));
  ```
  Note both arguments must be the same type for `std::clamp` template deduction: `std::clamp(v, 0, 255)` works when `v` is `int`; `std::clamp(someDouble, 0, 255)` fails to compile (deduces `double` vs `int`) — use `0.0, 255.0`.
- **Custom clamp argument-order bug**: with `int clamp(int low, int high, int v)`, the call `clamp(v, 0, 255)` binds `low = v`, `high = 0`, `v = 255`. Worked trace with the typical body `if (v < low) return low; if (v > high) return high; return v;` (inside the function: low = pixel value, high = 0, v = 255): for any pixel value <= 255 the first test `255 < pixel` is false, the second `255 > 0` is true, so it returns `0` — **every in-range pixel becomes black**. For a pixel value above 255 (e.g. 300) the first test is true and it returns 300 *unclamped*, which then wraps to 44 when stored. A different check order gives different wrong results, which is why this bug is confusing. Fixes, best first: (1) delete the custom function and use `std::clamp(v, 0, 255)`; (2) reorder its parameters to `(v, low, high)` to match the standard; (3) at minimum fix the call sites to `clamp(0, 255, v)`.
- A homemade function named `clamp` plus `using namespace std;` plus `#include <algorithm>` can also make overload resolution pick a surprising candidate — another reason to drop the custom one.
- Enabling `-Wconversion` makes GCC warn on many implicit narrowing stores like `p[i].r = v;` (see section 3), which surfaces exactly these spots.

### Gaps
- The CERT example code returned by the fetch tool was labelled "illustrative" and not verified verbatim against the CERT page; only the rule statement is cited.

---

## 3. Signed/unsigned comparisons (`int` vs `size_t`) and warnings

### Takeaway
`for (int i = 0; i < p.size(); i++)` compares a signed `int` to an unsigned `size_t`; GCC warns under `-Wall` in C++ (`-Wsign-compare`). It works for small images, but is a real bug if `i` can be negative or sizes exceed `INT_MAX`. Prefer `std::size_t`, or a range-for when you don't need the index.

### Cited Findings
- `-Wsign-compare`: "Warn when a comparison between signed and unsigned values could produce an incorrect result when the signed value is converted to unsigned. In C++, this warning is also enabled by -Wall. In C, it is also enabled by -Wextra." — [GCC Warning Options](https://gcc.gnu.org/onlinedocs/gcc/Warning-Options.html)
- `-Wconversion`: "Warn for implicit conversions that may alter a value"; in C++, signed/unsigned conversion warnings are off unless `-Wsign-conversion` is enabled explicitly. — [GCC Warning Options](https://gcc.gnu.org/onlinedocs/gcc/Warning-Options.html)
- A signed value compared to unsigned is converted to unsigned modulo 2^n (so `-1` becomes a huge number). — [cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)

### Inferences
- Classic failure: `int i = -1; if (i < p.size())` is **false** because `-1` becomes `SIZE_MAX`. Also `for (size_t i = n - 1; i >= 0; --i)` never ends (unsigned is always >= 0) — count down with `for (size_t i = n; i-- > 0; )`.
- Recommended loop styles:
  ```cpp
  for (std::size_t i = 0; i < p.size(); ++i) { p[i].r = 255 - p[i].r; }   // need index
  for (Pixel& px : p) { px.r = 255 - px.r; }                               // no index needed; note the &
  ```
  Forgetting the `&` (`for (Pixel px : p)`) modifies a copy and the image is unchanged — a very common beginner bug.
- For 2D loops over `int w, h` (as returned by stb), using `int x, y` is fine; convert once to `size_t` when indexing (see section 5).

### Gaps
- None material.

---

## 4. Integer vs float math: truncation, rounding, fixed point, performance

### Takeaway
Integer division truncates toward zero (`(r+g+b)/3` drops the fraction, biasing images slightly darker); add half the divisor before dividing, or compute in `float`/`double` and round with `std::lround`. Fixed-point (multiply by integer weights, then `>> 8`) is a classic fast trick; on modern desktop CPUs plain `float` math is usually fast enough for a learning project, so prefer clarity.

### Cited Findings
- `std::round` / `std::lround` (in `<cmath>`) round halfway cases **away from zero** regardless of rounding mode; `lround` returns `long`, `round` returns the floating type (e.g. `lround(2.5) == 3`). — [cppreference: std::round, std::lround](https://en.cppreference.com/w/cpp/numeric/math/round)
- Converting a floating value to an integer type truncates (and is UB if out of range) — not directly fetched; see Gaps.

### Inferences
- Rounded integer average: `int avg = (p.r + p.g + p.b + 1) / 3;` (adds ~half of 3); general form `(sum + n/2) / n` for non-negative sums.
- Float version with explicit rounding and clamp:
  ```cpp
  double lum = 0.299 * px.r + 0.587 * px.g + 0.114 * px.b;      // BT.601 luma weights
  int v = static_cast<int>(std::lround(lum));
  unsigned char g = static_cast<unsigned char>(std::clamp(v, 0, 255));
  ```
  Without `lround`, `static_cast<int>(254.9)` is `254` (truncation).
- Fixed-point equivalent: weights scaled by 256 and summing to 256 (e.g. 77, 150, 29): `int y = (77*px.r + 150*px.g + 29*px.b + 128) >> 8;` — the `+128` rounds; max intermediate is 255*256 = 65280, safely within `int`. Right-shifting negative values is implementation-defined before C++20, so only use `>>` on non-negative values.
- Watch for intermediate overflow in larger kernels: summing many `unsigned char` values into `int` is fine; summing into `unsigned char` or `short` is not.
- Performance: modern x86-64 CPUs have fast floating-point/SIMD units; with `-O2` the compiler can vectorize simple loops. For a beginner, correctness and readability first; measure before switching to fixed-point.

### Gaps
- Did not fetch a primary source for (a) the BT.601 coefficients, (b) the 77/150/29 fixed-point weights, (c) float-to-int truncation rules, or (d) benchmarks of float vs integer on modern CPUs. These are standard knowledge but uncited here; the performance claim in particular is a general expectation, not a measured fact.

---

## 5. Index math pitfalls: `y*w+x`, neighbor bounds, overflow, (x,y) <-> i

### Takeaway
With stb's row-major, top-left-first, tightly packed layout, pixel `(x, y)` lives at `i = y * w + x` (and in a raw byte buffer at `(y * w + x) * channels + c`). Guard every neighbor access (`x-1`, `x+1`, `y-1`, `y+1`) against the edges, and compute sizes in `std::size_t` so `w * h * 3` can't overflow `int` for huge images.

### Cited Findings
- stb_image output: "The pixel data consists of *y scanlines of *x pixels", each pixel N interleaved 8-bit components, "the first pixel pointed to is top-left-most in the image", and "There is no padding between image scanlines or between pixels, regardless of format." — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)
- SEI CERT INT31-C highlights that lossy/misinterpreted integer conversions are most dangerous in array indexing and allocation sizes (`size_t` arguments), where they can cause buffer overflows. — [SEI CERT INT31-C](https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/rules/integers-int/int31-c)
- Signed integer arithmetic overflow is undefined behavior (contrast with defined modulo conversion). — [cppreference: Implicit conversions](https://en.cppreference.com/w/cpp/language/implicit_conversion)

### Inferences
- Conversions:
  ```cpp
  std::size_t idx(int x, int y, int w) { return static_cast<std::size_t>(y) * w + x; }
  int x = static_cast<int>(i % w);
  int y = static_cast<int>(i / w);
  ```
  Common mistakes: `x * w + y` (swapped), `y * h + x` (uses height instead of width), and iterating `x` in the outer loop (still correct, but cache-unfriendly; put `y` outer, `x` inner).
- Overflow: `int w = 50000, h = 50000; int bytes = w * h * 3;` = 7.5e9, which overflows a 32-bit `int` (max ~2.1e9) → UB, likely a negative or tiny number passed to allocation/`memcpy`. Fix: `std::size_t bytes = static_cast<std::size_t>(w) * h * 3;` (cast *before* multiplying).
- Neighbor bounds options: (a) skip a 1-pixel border (`for y in 1..h-2`); (b) clamp coordinates (`int nx = std::clamp(x + dx, 0, w - 1);` "edge extend"); (c) write a `get(x, y)` helper that returns a default for out-of-range. Option (b) avoids black/unchanged borders.
- `std::vector::at(i)` throws on out-of-range and is a cheap debugging aid; `operator[]` does no checking. (Standard behavior; not separately fetched.)

### Gaps
- No primary source fetched for `vector::at` bounds checking; it is standard library behavior.

---

## 6. Struct padding: is `sizeof(Pixel) == 3` guaranteed? `memcpy` into `vector<Pixel>`

### Takeaway
Not guaranteed by the standard (padding is implementation-defined), but in practice a struct of three `unsigned char` has alignment 1 and size 3 on GCC/Clang/MSVC. Lock the assumption in with `static_assert`s; since `Pixel` is trivially copyable, `memcpy` into `std::vector<Pixel>` is then legitimate.

### Cited Findings
- Padding "may be inserted after some of its members" to satisfy alignment, and "The amount and placement of padding in a class type depend on the implementation." Example: `struct S { char a; char b; };` has `sizeof(S) == 2`, `alignof(S) == 1`, while `struct X { int n; char c; }` is 8 bytes (3 bytes padding). — [cppreference: Object](https://en.cppreference.com/w/cpp/language/object)
- "Objects of trivially-copyable types that are not potentially-overlapping subobjects are the only C++ objects that may be safely copied with std::memcpy or serialized to/from binary files..." A plain aggregate like `struct A { int m; };` is trivially copyable; adding a user-provided copy constructor or a virtual function makes it not. — [cppreference: std::is_trivially_copyable](https://en.cppreference.com/w/cpp/types/is_trivially_copyable)

### Inferences
- Add next to the struct:
  ```cpp
  #include <type_traits>
  struct Pixel { unsigned char r, g, b; };
  static_assert(sizeof(Pixel) == 3, "Pixel must be exactly 3 bytes to match stb RGB layout");
  static_assert(std::is_trivially_copyable_v<Pixel>, "Pixel must be memcpy-able");
  ```
- Correct load-and-copy:
  ```cpp
  int w, h, n;
  unsigned char* data = stbi_load(path, &w, &h, &n, 3);   // force 3 channels
  if (!data) { std::cerr << "load failed: " << stbi_failure_reason() << '\n'; return 1; }
  std::vector<Pixel> p(static_cast<std::size_t>(w) * h);
  std::memcpy(p.data(), data, p.size() * sizeof(Pixel));  // #include <cstring>
  stbi_image_free(data);
  ```
  Pitfalls: using `n` (channels in file, could be 4 for RGBA PNG) instead of `3` in the size; copying `w*h` bytes instead of `w*h*3`; forgetting `stbi_image_free`.
- A memcpy-free alternative that needs no padding assumption: loop and assign `p[i] = { data[3*i], data[3*i+1], data[3*i+2] };`.
- Adding an alpha member or a constructor later is fine (still trivially copyable unless copy ops are user-provided), but changes the size assertion — which is exactly what the `static_assert` is there to catch.
- Strict-aliasing nuance: `memcpy` (not `reinterpret_cast<Pixel*>(data)`) is the safe way to move the bytes; writing back via `reinterpret_cast<const unsigned char*>(p.data())` for `stbi_write_png` is allowed because accessing any object through `unsigned char` is permitted. (General rule; not separately fetched.)

### Gaps
- The aliasing statement above was not fetched/cited.

---

## 7. Random numbers: `rand()`/`srand(1)` vs `<random>`

### Takeaway
`rand()` without seeding behaves as if `srand(1)` was called, and the same seed always gives the same sequence — so "noise" or "glitch" filters produce identical output every run. That is useful for reproducible tests, but for varied output use `<random>`: seed a `std::mt19937` once and draw through a distribution.

### Cited Findings
- "If `std::rand()` is used before any calls to `srand()`, `std::rand()` behaves as if it was seeded with `srand(1)`." and "Each time `std::rand()` is seeded with the same seed, it must produce the same sequence of values." Seed once at program start, not repeatedly. — [cppreference: std::srand](https://en.cppreference.com/w/cpp/numeric/random/srand)
- The C library `rand`/`srand` are "available though not recommended"; `std::random_device` is normally non-deterministic but "implementations are allowed to implement std::random_device using a pseudo-random number engine" if no hardware entropy exists; none of the engines are cryptographically secure. — [cppreference: Pseudo-random number generation](https://en.cppreference.com/w/cpp/numeric/random)

### Inferences
- Recommended pattern:
  ```cpp
  #include <random>
  std::mt19937 rng(std::random_device{}());          // or rng(42) for reproducible output
  std::uniform_int_distribution<int> noise(-30, 30);
  for (Pixel& px : p) {
      int v = px.r + noise(rng);
      px.r = static_cast<unsigned char>(std::clamp(v, 0, 255));
  }
  ```
  Create the engine once (e.g. in `main` and pass by reference), not inside the per-pixel loop — re-creating/re-seeding per pixel is slow and can make results non-random.
- Good design: accept an optional seed on the command line so users can reproduce an output.
- `rand() % N` has modulo bias and `RAND_MAX` can be as small as 32767 (well-known; not fetched).

### Gaps
- Minimum `RAND_MAX` (32767) and modulo bias were not cited from a fetched source. Older MinGW GCC versions historically had a deterministic `std::random_device`; not verified for current toolchains.

---

## 8. stb_image / stb_image_write essentials

### Takeaway
Define `STB_IMAGE_IMPLEMENTATION` (and separately `STB_IMAGE_WRITE_IMPLEMENTATION`) in exactly one `.cpp` before including the header; everywhere else include the header normally. Always check `stbi_load`'s return for `NULL` and print `stbi_failure_reason()`, free with `stbi_image_free`, pass `desired_channels = 3` to get RGB regardless of file type, and check the write functions' return (0 = failure).

### Cited Findings
- "#define STB_IMAGE_IMPLEMENTATION before you include this file in *one* C or C++ file to create the implementation." — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)
- `stbi_uc *stbi_load(char const *filename, int *x, int *y, int *channels_in_file, int desired_channels);` — `x`/`y` output width/height; `channels_in_file` outputs the file's component count; `desired_channels` "if non-zero, # of image components requested in result"; `channels_in_file` still reports the original count even when you force a different count. — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)
- Returns NULL "on an allocation failure or if the image is corrupt or invalid"; `stbi_failure_reason()` gives "an extremely brief, end-user unfriendly explanation"; free with `stbi_image_free(data)`. — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)
- Output layout: rows top-to-bottom, top-left pixel first, interleaved components (1=grey, 2=grey+alpha, 3=RGB, 4=RGBA), no padding between rows or pixels. — [stb_image.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image.h)
- stb_image_write: define `STB_IMAGE_WRITE_IMPLEMENTATION` in one source file. `int stbi_write_png(char const *filename, int w, int h, int comp, const void *data, ptrdiff_t stride_in_bytes);` `stride_in_bytes` is the byte distance from the start of one row to the start of the next (for tightly packed RGB: `w * 3`; the code treats 0 as `w*comp`). Only PNG takes a stride in the basic API. — [stb_image_write.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image_write.h)
- `stbi_write_jpg` quality is 1–100 (higher = better/larger); 0 means default 90 and out-of-range values are clamped; JPEG ignores alpha. All write functions return 0 on failure, non-zero on success. `comp`: 1=Y, 2=YA, 3=RGB, 4=RGBA. — [stb_image_write.h](https://raw.githubusercontent.com/nothings/stb/master/stb_image_write.h)

### Inferences
- Project layout recommended for separate compilation:
  ```cpp
  // stb_impl.cpp  (the ONLY place these defines appear)
  #define STB_IMAGE_IMPLEMENTATION
  #include "stb_image.h"
  #define STB_IMAGE_WRITE_IMPLEMENTATION
  #include "stb_image_write.h"
  ```
  Other files just `#include "stb_image.h"`. This file rarely changes, so `make` only recompiles it once — the stb implementation is large and slow to compile.
- Defining the macro in two `.cpp` files → "multiple definition of `stbi_load`" linker errors. Defining it in zero → "undefined reference to `stbi_load`".
- **Don't `#include "something.cpp"`**: it pastes the whole file into the includer; if that `.cpp` is also compiled/linked separately you get multiple-definition errors, and any change forces recompiling everything. Use a `.h` with declarations + a `.cpp` with definitions, list every `.cpp` in the Makefile, and use `#pragma once` or include guards in headers.
- Writing from `std::vector<Pixel>`:
  ```cpp
  if (!stbi_write_png("out.png", w, h, 3, p.data(), w * 3)) std::cerr << "write failed\n";
  if (!stbi_write_jpg("out.jpg", w, h, 3, p.data(), 90))    std::cerr << "write failed\n";
  ```
  Wrong stride (e.g. `w` instead of `w*3`) produces a skewed/sheared or garbled image.
- Load errors on Windows are often a wrong working directory/relative path — print the path and `stbi_failure_reason()`.

### Gaps
- Did not verify stb_image's UTF-8/Windows wide-path handling (`STBI_WINDOWS_UTF8`) — relevant only if file names contain non-ASCII characters.

---

## 9. Makefile: `.PHONY`, the stray `test` file, recommended flags

### Takeaway
Make treats target names as files; because a file named `test` exists and `test` has no newer prerequisites, `make test` says "'test' is up to date" and does nothing. Declare non-file targets in `.PHONY` (and/or delete/rename the stray file). Build with warnings on; use sanitizers when debugging — but note GCC's AddressSanitizer generally doesn't work with MinGW on Windows.

### Cited Findings
- GNU make manual: a `clean` rule "will not work properly if a file named clean is ever created in this directory" since it "would always be considered up to date and its recipe would not be executed"; with `.PHONY: clean`, "'make clean' will run the recipe regardless of whether there is a file named clean." — [GNU make: Phony Targets](https://www.gnu.org/software/make/manual/html_node/Phony-Targets.html)
- `-Wsign-compare` is enabled by `-Wall` in C++; `-Wconversion` warns on implicit conversions that may alter a value. — [GCC Warning Options](https://gcc.gnu.org/onlinedocs/gcc/Warning-Options.html)
- `-fsanitize=address` enables AddressSanitizer ("a fast memory error detector"); use `-g` for meaningful output, `-fno-omit-frame-pointer` improves stack traces. `-fsanitize=undefined` enables UndefinedBehaviorSanitizer. — [GCC Instrumentation Options](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html)
- GCC ASan on MinGW/MSYS2: a GCC bug report says ASan was blocked on MS-ABI Windows targets and MinGW releases don't ship libasan — [GCC bug 90312](https://gcc.gnu.org/pipermail/gcc-bugs/2019-May/662686.html); gcc-help users report link failures with `-fsanitize=address` on MSYS2 — [gcc-help thread](https://inbox.sourceware.org/gcc-help/7df2837d-4ddf-c92c-e41c-aed5df39dc1d@gmail.com/T). An unofficial guide reports ASan works via MSYS2's clang64 environment (`mingw-w64-clang-x86_64-clang`) — [gist](https://gist.github.com/GoBigorGoHome/26eebe8db2ff28c3330018dcd1ae1fa1). LeakSanitizer is not supported on Windows — [google/sanitizers wiki](https://github.com/google/sanitizers/wiki/AddressSanitizerWindowsPort).

### Inferences
- Suggested Makefile:
  ```make
  CXX      := g++
  CXXFLAGS := -std=c++17 -Wall -Wextra -O2
  SRCS     := main.cpp image.cpp stb_impl.cpp
  OBJS     := $(SRCS:.cpp=.o)

  .PHONY: all test clean debug

  all: imgtool
  imgtool: $(OBJS)
  	$(CXX) $(CXXFLAGS) -o $@ $^
  %.o: %.cpp
  	$(CXX) $(CXXFLAGS) -c $< -o $@
  test: imgtool
  	./imgtool input.png out.png invert
  debug: CXXFLAGS := -std=c++17 -Wall -Wextra -g -O0 -fsanitize=undefined
  debug: clean imgtool
  clean:
  	rm -f $(OBJS) imgtool imgtool.exe
  ```
  Recipe lines must start with a TAB character, not spaces ("missing separator" error otherwise — well known, not fetched).
- Also delete/rename the stray `test` file — `.PHONY` fixes `make test`, but the file is still confusing.
- Optionally add `-Wconversion` (noisy but catches `unsigned char` narrowing) and `-Wshadow`; `-Werror` once the code is clean.
- On Windows with MinGW g++: `-fsanitize=undefined` may also lack a runtime library (unverified); if sanitizers don't link, use the MSYS2 clang64 toolchain, WSL (Linux, where both sanitizers work normally), or rely on `-g` + gdb + `vector::at`.

### Gaps
- No official statement found on whether current (2025–2026) MSYS2 GCC ships `libubsan`/`libasan`; only a 2019 bug report and user threads. Treat "ASan doesn't work with MinGW GCC" as likely-but-dated.

---

## 10. Installing g++ on Windows (MSYS2 / WinLibs)

### Takeaway
Two easy routes: MSYS2 (installer + package manager; `pacman -S mingw-w64-ucrt-x86_64-gcc` in the UCRT64 shell), or WinLibs (a standalone zip of GCC + MinGW-w64 + GDB + make; extract and add `mingw64\bin` to PATH). Pick UCRT builds on Windows 10/11.

### Cited Findings
- MSYS2: requires 64-bit Windows 10 (1809+); run installer, a UCRT64 terminal opens, install with `pacman -S mingw-w64-ucrt-x86_64-gcc`, verify with `gcc --version`. — [msys2.org](https://www.msys2.org/)
- WinLibs: "a standalone build" of GCC + MinGW-w64 including GDB, binutils and GNU Make; extract the archive, put `mingw64\bin` on PATH, location should not contain spaces. "Unless you are targetting older versions of Windows, UCRT as runtime library is the better choice." — [winlibs.com](https://winlibs.com/)

### Inferences
- MSYS2 users also need make: in UCRT64 shell `pacman -S make` (MSYS make) or `mingw-w64-ucrt-x86_64-make` (installs as `mingw32-make`). To use g++ from PowerShell/VS Code, add `C:\msys64\ucrt64\bin` to PATH (default install path; not stated on the fetched page).
- In WinLibs, make is named `mingw32-make.exe`; either call it by that name or copy/alias to `make`.
- Makefile recipes using `rm -f` and `./imgtool` need a POSIX shell (MSYS2 terminal or Git Bash); under plain cmd use `del` / `imgtool.exe`.

### Gaps
- PATH location `C:\msys64\ucrt64\bin` and make package names are from general knowledge, not from a fetched page.
