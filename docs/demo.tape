# VHS tape for recording docs/assets/demo.gif
# Build the CLI first:
#   cmake -B build-demo -DCMAKE_BUILD_TYPE=Release -DOPEN_METEO_BUILD_CLI=ON -DOPEN_METEO_BUILD_TESTS=OFF -DOPEN_METEO_BUILD_EXAMPLES=OFF
#   cmake --build build-demo --target open-meteo-fetch -j
# Then run:
#   vhs docs/demo.tape

Output docs/assets/demo.gif

Set Shell "bash"
Set FontSize 15
Set Width 920
Set Height 520
Set Padding 20
Set Theme "TokyoNight"
Set Framerate 24
Set TypingSpeed 40ms

Hide
Type 'export PS1="$ "'
Enter
Type 'export PATH="$PWD/build-demo:$PATH"'
Enter
Type "clear"
Enter
Show

Sleep 400ms
Type "open-meteo-fetch forecast 40.7128 -74.0060 --fahrenheit"
Enter
Sleep 2.5s

Type "open-meteo-fetch batch 40.7128,52.52,35.6762 -74.0060,13.41,139.6503"
Enter
Sleep 2.5s

Type "open-meteo-fetch geocode Berlin --country DE --count 3"
Enter
Sleep 2.5s
