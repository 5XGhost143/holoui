file(READ "${INPUT_FILE}" HEX_CONTENT HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " BYTE_LIST "${HEX_CONTENT}")

get_filename_component(OUT_DIR "${OUTPUT_FILE}" DIRECTORY)
file(MAKE_DIRECTORY "${OUT_DIR}")

string(CONCAT HEADER_TEXT
    "#pragma once\n\n"
    "namespace holo::shader {\n\n"
    "inline constexpr char ${ARRAY_NAME}[] = {\n"
    "    ${BYTE_LIST}0x00\n"
    "};\n\n"
    "}\n"
)

file(WRITE "${OUTPUT_FILE}" "${HEADER_TEXT}")
