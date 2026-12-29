# The table tools write their output next to their input, so they run on copies in
# the build directory. HOME points there too, so the user's settings cannot change
# the tables, and the NO_* variables stop the tools opening a display.
set(RUN_TOOL ${CMAKE_COMMAND} -E env
  HOME=${CMAKE_CURRENT_BINARY_DIR} NO_GTK_INIT= GCIN_NO_RELOAD=)

set(COPIED_INPUTS "")
function(copied_input file)
  list(FIND COPIED_INPUTS ${file} found)
  if(found EQUAL -1)
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${file}
      COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/${file} ${CMAKE_CURRENT_BINARY_DIR}/${file}
      DEPENDS ${file}
      VERBATIM)
    list(APPEND COPIED_INPUTS ${file})
    set(COPIED_INPUTS ${COPIED_INPUTS} PARENT_SCOPE)
  endif()
endfunction()

set(TABLES "")
function(table tool input)
  copied_input(${input})
  set(outputs "")
  foreach(output ${ARGN})
    list(APPEND outputs ${CMAKE_CURRENT_BINARY_DIR}/${output})
  endforeach()
  add_custom_command(OUTPUT ${outputs}
    COMMAND ${RUN_TOOL} $<TARGET_FILE:${tool}> ${input} ${TABLE_EXTRA_ARGS}
    DEPENDS ${tool} ${CMAKE_CURRENT_BINARY_DIR}/${input}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    VERBATIM)
  list(APPEND TABLES ${outputs})
  set(TABLES ${TABLES} PARENT_SCOPE)
  set(COPIED_INPUTS ${COPIED_INPUTS} PARENT_SCOPE)
endfunction()

table(tsa2d32 tsin.src tsin32 tsin32.idx)
table(tsa2d32 en-american.src en-american en-american.idx)
set(TABLE_EXTRA_ARGS s-tsin32)
table(tsa2d32 s-tsin.src s-tsin32 s-tsin32.idx)
unset(TABLE_EXTRA_ARGS)

foreach(name pho s-pho pho-huge s-pho-huge)
  table(phoa2d ${name}.tab2.src ${name}.tab2)
endforeach()

foreach(name NewCJ3 cj ar30 ar30-big dayi3 pinyin jyutping cj5 simplex symbols russian greek
    cj-punc latin-letters cj543 simplex-punc hangul ar33 array-symbols vims german array10a pho-char emoji)
  table(gcin2tab ${name}.cin ${name}.gtab)
endforeach()

foreach(name et et26 zo pinyin dvorak mitac colemak ibm hsu pinyin-no-tone)
  table(kbmcv ${name}.kbmsrc ${name}.kbm)
endforeach()

foreach(name pin-juyin pin-juyin2)
  table(pin-juyin ${name}.src ${name}.xlt)
endforeach()

copied_input(t2s-file.table)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/t2s.dat ${CMAKE_CURRENT_BINARY_DIR}/s2t.dat
  COMMAND ${RUN_TOOL} $<TARGET_FILE:t2s-file>
  DEPENDS t2s-file ${CMAKE_CURRENT_BINARY_DIR}/t2s-file.table
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  VERBATIM)
list(APPEND TABLES ${CMAKE_CURRENT_BINARY_DIR}/t2s.dat ${CMAKE_CURRENT_BINARY_DIR}/s2t.dat)

# the single-character entries of tsin.src
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tsin-1.src
  COMMAND ${RUN_TOOL} sh -c "$<TARGET_FILE:extr1> > tsin-1.src"
  DEPENDS extr1 ${CMAKE_CURRENT_BINARY_DIR}/tsin.src
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  VERBATIM)
list(APPEND TABLES ${CMAKE_CURRENT_BINARY_DIR}/tsin-1.src)

add_custom_target(data_tables ALL DEPENDS ${TABLES})

install(FILES ${TABLES}
  symbol-table gtab.list phrase.table phrase-ctrl.table hangul-phrase.txt emoji-phrase.txt
  DESTINATION ${GCIN_TABLE_DIR})
