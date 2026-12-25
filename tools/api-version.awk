# SPDX-License-Identifier: Apache-2.0
# Read the three literal decimal definitions from the public version header.
$1 == "#define" && $2 == "LIBAI_API_VERSION_MAJOR" { major=$3; majors++ }
$1 == "#define" && $2 == "LIBAI_API_VERSION_MINOR" { minor=$3; minors++ }
$1 == "#define" && $2 == "LIBAI_API_VERSION_PATCH" { patch=$3; patches++ }
END {
    if (majors != 1 || minors != 1 || patches != 1 ||
        major !~ /^(0|[1-9][0-9]*)$/ || minor !~ /^(0|[1-9][0-9]*)$/ ||
        patch !~ /^(0|[1-9][0-9]*)$/) exit 1
    printf "%s.%s.%s\n", major, minor, patch
}
