# SPDX-License-Identifier: Apache-2.0
# Read the three literal decimal definitions from the public version header.
{ sub(/\r$/, ""); sub(/^[ \t]*#[ \t]*/, "#") }
$1 == "#undef" && $2 ~ /^LIBAI_API_VERSION_(MAJOR|MINOR|PATCH)$/ { invalid=1 }
$1 == "#define" && $2 ~ /^LIBAI_API_VERSION_(MAJOR|MINOR|PATCH)\(/ { invalid=1 }
$1 == "#define" && $2 == "LIBAI_API_VERSION_MAJOR" { major=$3; majors++; if (NF != 3) invalid=1 }
$1 == "#define" && $2 == "LIBAI_API_VERSION_MINOR" { minor=$3; minors++; if (NF != 3) invalid=1 }
$1 == "#define" && $2 == "LIBAI_API_VERSION_PATCH" { patch=$3; patches++; if (NF != 3) invalid=1 }
END {
    if (invalid || majors != 1 || minors != 1 || patches != 1 ||
        major !~ /^(0|[1-9][0-9]*)$/ || minor !~ /^(0|[1-9][0-9]*)$/ ||
        patch !~ /^(0|[1-9][0-9]*)$/) exit 1
    if (mode == "defines")
        printf "-DLIBAI_EXPECT_VERSION_MAJOR=%s -DLIBAI_EXPECT_VERSION_MINOR=%s -DLIBAI_EXPECT_VERSION_PATCH=%s\n", major, minor, patch
    else
        printf "%s.%s.%s\n", major, minor, patch
}
