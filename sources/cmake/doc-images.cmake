# Code of the illustrations in docs/language.md and docs/langage.md: the block under
# <summary><code>images/name.layout</code></summary> is the content of docs/images/name.layout.
#
#     cmake -DDOCS=docs -P doc-images.cmake                 checks the blocks
#     cmake -DDOCS=docs -DUPDATE=ON -P doc-images.cmake     writes them
set(errors "")
foreach (doc IN ITEMS language.md langage.md)
    file(READ "${DOCS}/${doc}" rest)
    string(REPLACE "\r" "" rest "${rest}")
    set(old "${rest}")
    set(new "")
    set(start "<summary><code>images/")
    set(end "</code></summary>")

    while (TRUE)
        string(FIND "${rest}" "${start}" position)
        if (position EQUAL -1)
            break()
        endif ()
        string(LENGTH "${start}" length)
        math(EXPR position "${position} + ${length}")
        string(SUBSTRING "${rest}" 0 ${position} before)
        string(SUBSTRING "${rest}" ${position} -1 rest)

        string(FIND "${rest}" "${end}" position)
        string(SUBSTRING "${rest}" 0 ${position} name)
        string(FIND "${rest}" "</details>" position)
        if (position EQUAL -1 OR NOT EXISTS "${DOCS}/images/${name}")
            message(FATAL_ERROR "${doc}: images/${name}: missing file or </details>")
        endif ()
        string(SUBSTRING "${rest}" ${position} -1 rest)

        file(READ "${DOCS}/images/${name}" code)
        string(REPLACE "\r" "" code "${code}")
        string(APPEND new "${before}${name}${end}\n\n```\n${code}```\n\n")
    endwhile ()
    string(APPEND new "${rest}")

    # Each illustration has its block.
    string(REGEX MATCHALL "images/[a-z-]+\\.svg" images "${old}")
    foreach (image IN LISTS images)
        string(REPLACE ".svg" ".layout" layout "${image}")
        string(FIND "${old}" "<summary><code>${layout}</code></summary>" position)
        if (position EQUAL -1)
            string(APPEND errors "${doc}: no code block for ${layout}\n")
        endif ()
    endforeach ()

    if (NOT new STREQUAL old)
        if (UPDATE)
            file(WRITE "${DOCS}/${doc}" "${new}")
        else ()
            string(APPEND errors "${doc}: code blocks not up to date (target docs-images)\n")
        endif ()
    endif ()
endforeach ()

if (errors)
    message(FATAL_ERROR "${errors}")
endif ()
