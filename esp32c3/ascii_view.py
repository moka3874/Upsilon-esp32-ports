fb = open('esp32c3/screen_test.raw', 'rb').read()
shades = " .:-=+*#%@"
for ty in range(40):
    line = ""
    for tx in range(80):
        s = 0
        for y in range(6):
            for x in range(4):
                o = ((ty * 6 + y) * 320 + tx * 4 + x) * 2
                px = (fb[o] << 8) | fb[o + 1]
                r, g, b = (px >> 11) & 31, (px >> 5) & 63, px & 31
                s += r * 33 + g * 65 + b * 33
        lum = s // (24 * 33)
        line += shades[min(9, lum * 10 // 64)]
    print(line)
