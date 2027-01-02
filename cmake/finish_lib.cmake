# Makes lib ready to ship after windeployqt filled it: without what YASB never loads, with the C++ runtime, and with the
# manifest that tells Windows which DLLs are in it.

# windeployqt copies all of a kind. These parts have no use here, relative to lib.
set(UNUSED
    # Files only Qt's tools read, and the QML debugger
    qml/QtQuick/tooling
    plugins/qmltooling
    # Databases, but for the SQLite of QtQuick.LocalStorage
    plugins/sqldrivers/qsqlibase.dll
    plugins/sqldrivers/qsqlmimer.dll
    plugins/sqldrivers/qsqloci.dll
    plugins/sqldrivers/qsqlodbc.dll
    plugins/sqldrivers/qsqlpsql.dll
    # Touch input past Windows, and TLS that can't connect
    plugins/generic
    plugins/tls/qcertonlybackend.dll
    # Qt Widgets, which nothing here is made with
    plugins/styles
    Qt6Widgets.dll
    # Controls styles. YASB runs FluentWinUI3, which builds on Fusion and Basic.
    qml/QtQuick/Controls/Imagine
    qml/QtQuick/Controls/Material
    qml/QtQuick/Controls/Universal
    qml/QtQuick/Controls/Windows
    qml/QtQuick/Controls/Native
    qml/QtQuick/NativeStyle
    Qt6QuickControls2Imagine.dll
    Qt6QuickControls2ImagineStyleImpl.dll
    Qt6QuickControls2Material.dll
    Qt6QuickControls2MaterialStyleImpl.dll
    Qt6QuickControls2Universal.dll
    Qt6QuickControls2UniversalStyleImpl.dll
    Qt6QuickControls2Windows.dll
    Qt6QuickControls2WindowsStyleImpl.dll
    Qt6QuickNativeStyle.dll
)
foreach(NAME ${UNUSED})
    file(REMOVE_RECURSE ${LIB_DIR}/${NAME})
endforeach()

if(RUNTIME)
    file(COPY ${RUNTIME} DESTINATION ${LIB_DIR})
endif()

file(GLOB DLLS RELATIVE ${LIB_DIR} ${LIB_DIR}/*.dll)
set(FILES "")
foreach(DLL ${DLLS})
    string(APPEND FILES "  <file name=\"${DLL}\"/>\n")
endforeach()
file(WRITE ${LIB_DIR}/lib.manifest "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>
<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">
  <assemblyIdentity type=\"win32\" name=\"lib\" version=\"1.0.0.0\" processorArchitecture=\"${ARCHITECTURE}\"/>
${FILES}</assembly>
")
