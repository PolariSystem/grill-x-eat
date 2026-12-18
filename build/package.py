"""Create a reproducible, installable archive from the three release files."""
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

root, output = map(Path, sys.argv[1:])
with ZipFile(output, "w") as archive:
    for name in ("manifest.json", "LICENSE", "romfs/nativeNX/plugins/grill_x_eat.nro"):
        entry = ZipInfo(f"{root.name}/{name}")
        entry.create_system = 3
        entry.external_attr = 0o100644 << 16
        archive.writestr(entry, (root / name).read_bytes(), compress_type=ZIP_DEFLATED)
print(f"Packaged {output}")
