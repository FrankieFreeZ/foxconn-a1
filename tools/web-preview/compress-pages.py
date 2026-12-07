"""Generate the gzip pages and compile-time A1 web variant macro."""

import argparse
import gzip
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("variant", nargs="?", choices=("standard", "firefly"), default="standard")
parser.add_argument("sensor", nargs="?", choices=("dht11", "no-dht11"), default="dht11")
args = parser.parse_args()

ui = Path(__file__).resolve().parents[2] / "a1" / "web" / "ui"
for name in ("setup", "control"):
    source = (ui / f"{name}.html").read_bytes()
    if args.sensor == "no-dht11":
        source = re.sub(rb"(?:<!-- |/\* )DHT11_BEGIN.*?DHT11_END(?: -->| \*/)", b"", source, flags=re.S)
    palette = (ui / "firefly" / f"{name}.css").read_bytes()
    for output, data in (
        (ui / f"{name}.html.gz", source),
        (ui / "firefly" / f"{name}.html.gz", source.replace(b"</style>", b"\n" + palette + b"</style>", 1)),
    ):
        if output.exists() and gzip.decompress(output.read_bytes()) == data:
            continue
        with output.open("wb") as file:
            with gzip.GzipFile(filename="", mode="wb", fileobj=file, mtime=0) as page:
                page.write(data)

header = ui / "web_variant.generated.h"
macro = f"#define A1_WEB_FIREFLY {int(args.variant == 'firefly')}\n"
macro += f"#define A1_ENABLE_DHT11 {int(args.sensor == 'dht11')}\n"
if not header.exists() or header.read_text() != macro:
    header.write_text(macro)
