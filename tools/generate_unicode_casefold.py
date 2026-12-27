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
        '#include "OmUtil/OmUtilStr.h"',
        "",
        "#include <algorithm>",
        "#include <cstddef>",
        "",
        "namespace",
        "{",
        "struct CaseFoldMapping",
        "{",
        "  char32_t source;",
        "  char32_t target;",
        "};",
        "",
        "// Common (C) and simple (S) mappings from Unicode CaseFolding-15.0.0.txt.",
        "// Full (F) and Turkic (T) mappings are intentionally excluded.",
        "constexpr CaseFoldMapping mappings[] = {",
    ]
    lines.extend(f"  {{0x{source:06X}, 0x{target:06X}}}," for source, target in mappings)
    lines.extend([
        "};",
        "",
        "constexpr std::size_t mappingCount = sizeof(mappings) / sizeof(mappings[0]);",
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
        "",
        "bool decodeCodepoints(const OmWString& input, std::vector<char32_t>* output)",
        "{",
        "  output->clear();",
        "  output->reserve(input.size());",
        "  for(size_t i = 0; i < input.size(); ++i) {",
        "    uint32_t codepoint = static_cast<uint32_t>(input[i]);",
        "    if(sizeof(wchar_t) == 2 && codepoint >= 0xD800 && codepoint <= 0xDBFF) {",
        "      if(i + 1 >= input.size())",
        "        return false;",
        "      const uint32_t low = static_cast<uint32_t>(input[++i]);",
        "      if(low < 0xDC00 || low > 0xDFFF)",
        "        return false;",
        "      codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);",
        "    } else if(codepoint >= 0xD800 && codepoint <= 0xDFFF) {",
        "      return false;",
        "    }",
        "    if(codepoint > 0x10FFFF)",
        "      return false;",
        "    output->push_back(codepoint);",
        "  }",
        "  return true;",
        "}",
        "",
        "void appendCodepoint(OmWString* output, char32_t codepoint)",
        "{",
        "  if(sizeof(wchar_t) == 2 && codepoint > 0xFFFF) {",
        "    const char32_t supplementary = codepoint - 0x10000;",
        "    output->push_back(static_cast<wchar_t>(0xD800 + (supplementary >> 10)));",
        "    output->push_back(static_cast<wchar_t>(0xDC00 + (supplementary & 0x3FF)));",
        "  } else {",
        "    output->push_back(static_cast<wchar_t>(codepoint));",
        "  }",
        "}",
        "}",
        "",
        "bool Om_pathCollisionKey(OmWString* key, const OmWString& path)",
        "{",
        "  if(!key)",
        "    return false;",
        "  key->clear();",
        "  std::vector<char32_t> codepoints;",
        "  if(!decodeCodepoints(path, &codepoints))",
        "    return false;",
        "  key->reserve(path.size());",
        "  for(const char32_t codepoint : codepoints) {",
        "    appendCodepoint(key, codepoint == L'\\\\' ? U'/' : simpleCaseFold(codepoint));",
        "  }",
        "  return true;",
        "}",
        "",
        "bool Om_findPathCollision(OmPathCollision* collision, const OmWString& first, const OmWString& second)",
        "{",
        "  if(!collision)",
        "    return false;",
        "  collision->first.clear();",
        "  collision->second.clear();",
        "  if(first == second)",
        "    return false;",
        "  OmWString firstKey;",
        "  OmWString secondKey;",
        "  if(!Om_pathCollisionKey(&firstKey, first) || !Om_pathCollisionKey(&secondKey, second) || firstKey != secondKey)",
        "    return false;",
        "  collision->first = first;",
        "  collision->second = second;",
        "  return true;",
        "}",
        "",
    ])

    output = pathlib.Path(__file__).resolve().parents[1] / "src" / "OmUtil" / "OmUtilUnicode.cpp"
    with output.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write("\n".join(lines))
    print(f"Wrote {output} with {len(mappings)} mappings for Unicode {UNICODE_VERSION}")


if __name__ == "__main__":
    main()
