:: libarchive comes from vcpkg (vcpkg.json): set VCPKG_ROOT to a vcpkg checkout, or pass -DCMAKE_GENERATOR_INSTANCE=<Visual Studio install dir> to use the vcpkg bundled with Visual Studio.
:: if the nuget package configuration fails, make sure
:: Tools -> Options -> NuGet Package Manager -> Package Sources contains 'https://api.nuget.org/v3/index.json.'

cmake -DCMAKE_INSTALL_PREFIX=install -G "Visual Studio 17 2022" -B vs2022 .
start "" vs2022\debugviewpp.sln
