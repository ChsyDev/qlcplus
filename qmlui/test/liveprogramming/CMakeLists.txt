add_executable(liveprogramming_test
    liveprogramming_test.cpp
    ../../fixtureeditor/pdfimporter.cpp ../../fixtureeditor/pdfimporter.h
)
target_link_libraries(liveprogramming_test PRIVATE qmluitestlib)
