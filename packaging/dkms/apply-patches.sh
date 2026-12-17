#!/bin/sh
set -eu

patch_command=$1
output=$2
source=$3
shift 3

work_dir=$(mktemp -d "${output}.XXXXXX")
trap 'rm -rf -- "$work_dir"' EXIT
trap 'exit 1' HUP INT TERM
staged_source="$work_dir/linuwu_sense.c"
cp -- "$source" "$staged_source"

for patch_file do
    "$patch_command" --batch --forward --fuzz=0 --no-backup-if-mismatch \
        --input="$patch_file" "$staged_source"
done

mv -- "$staged_source" "$output"
