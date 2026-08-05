# Applies a strict warning set to an INTERFACE/library target.
function(lobengine_set_warnings target)
    target_compile_options(${target} INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion
        -Wold-style-cast
        -Wnon-virtual-dtor
        -Woverloaded-virtual
        -Wnull-dereference
        -Wdouble-promotion
    )
endfunction()
