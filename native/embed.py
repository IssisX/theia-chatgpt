import pathlib, struct, sys
src, out, name = sys.argv[1:]
data = pathlib.Path(src).read_bytes()
words = struct.unpack("<%dI" % (len(data)//4), data)
pathlib.Path(out).write_text("#pragma once\n#include <cstdint>\ninline constexpr uint32_t " + name + "[] = {" + ",".join(hex(x) for x in words) + "};\n")
