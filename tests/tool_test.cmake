# Runs the command-line tool on the demo and checks its answers and its exit codes.
#   cmake -DTOOL=path/of/subckt_match -DDEMO=path/of/demo -DOUT=folder/for/results -P tool_test.cmake
file(MAKE_DIRECTORY ${OUT})

function(run code)
  execute_process(COMMAND ${TOOL} ${ARGN} WORKING_DIRECTORY ${DEMO}
                  RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT result EQUAL code)
    message(SEND_ERROR "exit code ${result} instead of ${code}: ${ARGN}\n${out}${err}")
  endif()
  set(output "${out}${err}" PARENT_SCOPE)
endfunction()

function(expect text)
  if(NOT output MATCHES "${text}")
    message(SEND_ERROR "\"${text}\" is not in the output:\n${output}")
  endif()
endfunction()

# From SPICE files. One mistake is known: blk_062 is more similar to a level shifter than to what it was made from.
run(0 --examples examples --candidates candidates --lib cells --truth truth.csv
    --csv ${OUT}/spice.csv --json ${OUT}/spice.json --html ${OUT}/spice.html)
expect("right example ranked first: 6[78] of 68")
expect("unrelated circuits not accepted: 20 of 20")

# The same circuits as JSON lines, the way in for other tools: the results have to be the same, apart from the file.
run(0 --examples examples --lib cells --export ${OUT}/examples.jsonl)
expect("wrote 19 circuits")
run(0 --candidates candidates --lib cells --export ${OUT}/candidates.jsonl)
expect("wrote 88 circuits")
run(0 --examples ${OUT}/examples.jsonl --candidates ${OUT}/candidates.jsonl --csv ${OUT}/json.csv)
foreach(name spice json)
  file(READ ${OUT}/${name}.csv ${name})
  string(REGEX REPLACE ",[^,\n]*\n" "\n" ${name} "${${name}}")
endforeach()
if(NOT spice STREQUAL json)
  message(SEND_ERROR "the results from SPICE and from JSON differ, see ${OUT}")
endif()

# Only some types of matches: these lines are the same as in the complete result, apart from the status and the rank.
function(lines out name pattern)
  file(STRINGS ${OUT}/${name}.csv all)
  set(result "")
  foreach(line IN LISTS all)
    string(REPLACE ";" "|" line "${line}")
    if(line MATCHES "^([^,]*),[^,]*,[0-9]+,(.*)$")
      set(line "${CMAKE_MATCH_1},${CMAKE_MATCH_2}")
      if(line MATCHES "${pattern}")
        list(APPEND result "${line}")
      endif()
    endif()
  endforeach()
  set(${out} "${result}" PARENT_SCOPE)
endfunction()

function(check_types pattern)
  run(0 --examples examples --candidates candidates --lib cells --only ${ARGN} --csv ${OUT}/some.csv
      --json ${OUT}/some.json --html ${OUT}/some.html)
  string(REGEX REPLACE "[,;]" ", " types "${ARGN}")
  expect("BEST CANDIDATES FOR EACH EXAMPLE  .only ${types}.")
  expect("[0-9]+ of 88 candidates do not match in this way")
  lines(want spice "${pattern}")
  lines(got some "")
  if(NOT got OR NOT got STREQUAL want)
    message(SEND_ERROR "--only ${types}: not the lines of the complete result, see spice.csv and some.csv in ${OUT}")
  endif()
  file(STRINGS ${OUT}/some.csv csv REGEX "^[^,]*,[A-Z ]+,1,")
  list(LENGTH csv candidates)
  file(STRINGS ${OUT}/some.json json REGEX "^{\"candidate\": .*\"matches\": .{\"example\"")
  list(LENGTH json objects)
  if(NOT candidates EQUAL objects)
    message(SEND_ERROR "--only ${types}: ${candidates} candidates in the CSV file, ${objects} in the JSON file")
  endif()
  file(READ ${OUT}/some.html html)
  if(NOT html MATCHES "Only these types of matches are listed: ${types}<")
    message(SEND_ERROR "the report does not say that it only lists ${types}")
  endif()
endfunction()

# After the example come the verdict, the same function or not, and N and P swapped or not.
set(same ",(IDENTICAL|EQUIVALENT),(yes|no),no,")
set(function ",[A-Z ]+,yes,(yes|no),")
set(contains ",CONTAINS,(yes|no),no,")
check_types("${same}" same)
check_types("${function}" same-function)
check_types("${contains}" contains)
check_types(",(PART OF|CONTAINS VARIANT),(yes|no),no," part-of,contains-variant)
check_types(",[A-Z ]+,(yes|no),yes," swapped)
check_types("${same}|${function}|${contains}" same same-function contains)
run(0 --examples examples --candidates candidates --lib cells --except part-of,contains-variant Similar swapped
    --csv ${OUT}/except.csv)
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${OUT}/some.csv ${OUT}/except.csv RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(SEND_ERROR "--except gives something else than --only with the other types, see ${OUT}")
endif()
run(2 --examples examples --candidates candidates --only contain)
expect("'contain' is none of the types: same same-function contains")
run(2 --examples examples --candidates candidates --only same --except same,contains)
expect("nothing to look for")
run(2 --examples examples --candidates candidates --only same-function --no-function)
expect("exclude each other")

# Cells of an include file are candidates, but no examples. The library has cells that none of the files defines.
file(WRITE ${OUT}/cells.inc "* cells
.subckt inv a z vdd vss
m1 z a vss vss nch w=1u l=30n
x1 z a vdd vdd pch_mac w=2u l=30n
.ends
.subckt pch_mac d g s b w=1u l=30n
m1 d g s b pch w=w l=l
.ends
")
file(WRITE ${OUT}/library.sp "* library
.subckt pass a z en enb vdd vss
m1 z en a vss nch w=1u l=30n
m2 z enb a vdd pch w=1u l=30n
.ends
")
set(latch "x1 d n1 ck ckb vdd vss pass\nx2 n1 q vdd vss inv\nx3 q n1 vdd vss inv")
set(undefined "x4 d d nowhere")
file(WRITE ${OUT}/example.sp "* example\n.include 'cells.inc'\n.subckt latch d ck ckb q vdd vss\n${latch}\n.ends\n.end\n")
file(WRITE ${OUT}/flat.sp "* candidate\n.include 'cells.inc'\n${latch}\n${undefined}\n.end\n")
run(0 --examples ${OUT}/example.sp --candidates ${OUT}/flat.sp ${OUT}/example.sp --lib ${OUT}/library.sp)
expect("Read 1 examples")
expect("not as examples [^\n]*: inv\n")
expect("flat +6 +SAME +latch +100.0 +IDENTICAL")
expect("latch +6 +SAME +latch +100.0 +IDENTICAL")
expect("SUMMARY  3 candidates")
expect("1 cells are called but defined nowhere: nowhere")
run(0 --examples ${OUT}/example.sp --all-examples --candidates ${OUT}/flat.sp --lib ${OUT}/library.sp)
expect("Read 2 examples")

run(0 --examples examples --lib cells --show ota_5t)
expect("ota_5t")
run(0 --help)
expect("--candidates PATH")
expect("SPICE files are read by")
run(2)
run(2 --examples examples --candidates candidates --no-such-option)
expect("no-such-option")
run(2 --examples examples --candidates candidates --threads many)
expect("many")
run(1 --examples examples --candidates no/such/folder)
expect("no/such/folder")
run(1 --examples examples --candidates truth.csv)
