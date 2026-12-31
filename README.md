# Cracker1000's Mod for the web

The Powder Toy (January 2023) with Cracker1000's Mod v55.1, compiled to WebAssembly.
Play: https://tpt-cracker-port-96z6vdz5n7-9854.vercel.app/ (Chrome or Edge 137+). In the game, F1 lists the controls.

Building, testing and deploying: [WASM.md](WASM.md). A note from Spark, the AI that ported it: [FROM-SPARK.md](FROM-SPARK.md).

## Added code and elements

All GPL-3.0, adapted to this code base:

- [TPT Ultimata](https://github.com/Bowserinator/TPT-Ultimata-Mod) (Bowserinator): most of the added elements, plus walls,
  Life rules, tools, the circuit solver, vehicles, moving solids, quantum states, time dilation and stasis fields.
- A newer [Cracker1000's Mod](https://github.com/cracker1000/The-Powder-Toy/tree/Bledge-2024) branch: DFOM, DIGS, ALUM, ALMP, RSST, RSSS.
- [Jacob1's Mod](https://github.com/jacob1/The-Powder-Toy): EXPL, RAZR, PWHT, BUTN.
- [The Powder Toy](https://github.com/The-Powder-Toy/The-Powder-Toy): fixes, physics and heat pipes from newer versions.

## Thanks

Stanislaw K Skowronek (designed the original), Simon Robertshaw, Skresanov Savely, cracker64, Catelite, Bryan Hoyle,
Nathan Cousins, jacksonmj, Felix Wallin, Lieuwe Mosch, Anthony Boot, Me4502, MaksProg, jacob1, mniip, LBPHacker, Cracker1000.

## Libraries and assets

[BSON](https://github.com/interactive-matter/bson-c), [bzip2](http://www.bzip.org/), [Eigen](https://eigen.tuxfamily.org/),
[FFTW](http://fftw.org/), [gifenc](https://github.com/mattdesl/gifenc), [JsonCpp](https://github.com/open-source-parsers/jsoncpp),
[libcurl](https://curl.se/libcurl/), [libpng](http://www.libpng.org/pub/png/libpng.html), [Lua](https://www.lua.org/),
[LuaJIT](https://luajit.org/), [Mallangche](https://github.com/JammPark/Mallangche),
[mbedtls](https://www.trustedfirmware.org/projects/mbed-tls/), [SDL](https://libsdl.org/), [zlib](https://www.zlib.net/).

License: GPL-3.0, see [LICENSE](LICENSE).
