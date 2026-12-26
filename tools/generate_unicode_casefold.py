import pathlib
import urllib.request

UNICODE_VERSION = "15.0.0"
SOURCE_URL = f"https://www.unicode.org/Public/{UNICODE_VERSION}/ucd/CaseFolding.txt"


def main():
    with urllib.request.urlopen(SOURCE_URL, timeout=30) as response:
        source = response.read().decode("utf-8")

    mappings = []
    for line in source.splitlines():
        record = line.split("#", 1)[0].strip()
        if not record:
            continue
        fields = [field.strip() for field in record.split(";")]
        if fields[1] not in {"C", "S"}:
            continue
        targets = fields[2].split()
        if len(targets) != 1:
            raise RuntimeError(f"Unexpected simple mapping: {record}")
        mappings.append((int(fields[0], 16), int(targets[0], 16)))

    mappings.sort()
    if len({source for source, _ in mappings}) != len(mappings):
        raise RuntimeError("Duplicate case-fold source codepoint")

    lines = [
        '#include "tsc/UnicodeCaseFold.h"',
        "",
        "#include <algorithm>",
        "#include <cstddef>",
        "",
        "namespace tsc",
        "{",
        "namespace detail",
        "{",
        "namespace",
        "{",
        "struct CaseFoldMapping",
        "{",
        "  char32_t source;",
        "  char32_t target;",
        "};",
        "",
        "constexpr CaseFoldMapping mappings[] = {",
    ]
    lines.extend(f"  {{0x{source:06X}, 0x{target:06X}}}," for source, target in mappings)
    lines.extend([
        "};",
        "",
        "constexpr std::size_t mappingCount = sizeof(mappings) / sizeof(mappings[0]);",
        "",
        "}",
        "",
        "char32_t simpleCaseFold(char32_t codepoint)",
        "{",
        "  const auto found = std::lower_bound(mappings, mappings + mappingCount, codepoint,",
        "    [](const CaseFoldMapping& mapping, char32_t value) { return mapping.source < value; });",
        "  if(found != mappings + mappingCount && found->source == codepoint) {",
        "    return found->target;",
        "  }",
        "  return codepoint;",
        "}",
        "}",
        "}",
        "",
    ])

    output = pathlib.Path(__file__).resolve().parents[1] / "src" / "tsc" / "UnicodeCaseFold.cpp"
    with output.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write("\n".join(lines))
    print(f"Wrote {output} with {len(mappings)} mappings for Unicode {UNICODE_VERSION}")


if __name__ == "__main__":
    main()
