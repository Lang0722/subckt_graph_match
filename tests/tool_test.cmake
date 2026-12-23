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

run(0 --examples examples --lib cells --show ota_5t)
expect("ota_5t")
run(0 --help)
expect("--candidates PATH")
run(2)
run(2 --examples examples --candidates candidates --no-such-option)
expect("no-such-option")
run(2 --examples examples --candidates candidates --threads many)
expect("many")
run(1 --examples examples --candidates no/such/folder)
expect("no/such/folder")
run(1 --examples examples --candidates truth.csv)
