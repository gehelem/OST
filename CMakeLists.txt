cmake_minimum_required(VERSION 3.5...4.99)
PROJECT(OST C CXX)
LIST(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake_modules/")
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_BUILD_WITH_INSTALL_RPATH ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-sized-deallocation>)
add_compile_options(-fPIC)

#get_cmake_property(_variableNames VARIABLES)
#list (SORT _variableNames)
#foreach (_variableName ${_variableNames})
#    message(STATUS "${_variableName}=${${_variableName}}")
#endforeach()
set(THREADS_PREFER_PTHREAD_FLAG ON)

#find_package(Qt5Core)
find_package(Git)
find_package(CFITSIO REQUIRED)

find_package(INDI REQUIRED)
#find_package(INDI COMPONENTS clientqt5 REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
find_package(Nova REQUIRED)
find_package(GSL REQUIRED)
# Scoped to what inspector/stacker actually call (issue #258) - a bare
# find_package(OpenCV REQUIRED) pulls every module the installed build
# ships (55 on a typical distro package), linked wholesale into
# ostbasemodule and therefore every OST module process. Component names
# aren't known until the version is (OpenCV 5, confirmed on Arch's
# opencv5 package, renames calib3d to calib and features2d to features,
# and moves contourArea()/boundingRect() out of imgproc into a new
# geometry module - inspector.cpp already version-guards the header for
# this), so probe the version first with no COMPONENTS, then request the
# real list.
find_package(OpenCV REQUIRED)
if(OpenCV_VERSION_MAJOR GREATER_EQUAL 5)
    find_package(OpenCV REQUIRED COMPONENTS core imgproc features calib geometry)
else()
    find_package(OpenCV REQUIRED COMPONENTS core imgproc features2d calib3d)
endif()
find_package(WCSLIB REQUIRED)
find_package(QT NAMES Qt6 COMPONENTS Gui Widgets Core Concurrent Network WebSockets Sql Scxml StateMachine Xml REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Gui Widgets Core Concurrent Network WebSockets Sql Scxml StateMachine Xml)
# System package (ppa:mutlaqja/ppa on Debian/Ubuntu, native on Arch/Fedora,
# issue #298) - CONFIG forces the package's own StellarSolverConfig.cmake,
# bypassing cmake_modules/FindStellarSolver.cmake (legacy Module-mode finder,
# would otherwise shadow it since both are named for the same package).
find_package(StellarSolver REQUIRED CONFIG)
get_target_property(STELLARSOLVER_INCLUDE_DIR StellarSolver::stellarsolver INTERFACE_INCLUDE_DIRECTORIES)
find_library(avahi-client-lib avahi-client REQUIRED)
find_library(avahi-common-lib avahi-common REQUIRED)
find_path(avahi-client-includes avahi-client/client.h REQUIRED)
find_path(avahi-common-includes avahi-common/defs.h REQUIRED)




include_directories(${CMAKE_CURRENT_BINARY_DIR})
include_directories(${CMAKE_CURRENT_SOURCE_DIR})
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/modules)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dummy)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/modules/indipanel)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/utils)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/model)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues)
include_directories(${INDI_INCLUDE_DIR})
include_directories(${CFITSIO_INCLUDE_DIR})
include_directories(${GSL_INCLUDE_DIRS})
include_directories(${Qt${QT_VERSION_MAJOR}_DIR})
include_directories(${STELLARSOLVER_INCLUDE_DIR} ${STELLARSOLVER_INCLUDE_DIR}/astrometry)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf)

include(CMakeCommon)

# Generate .qm files from .ts files using lrelease
set(TS_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/ost_fr.ts
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/ost_en.ts
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/ost_de.ts
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/ost_es.ts
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/ost_it.ts
)

find_program(QT_LRELEASE_EXECUTABLE
    NAMES lrelease-qt6 lrelease
    HINTS
        /usr/lib/qt6/bin
        /usr/lib/x86_64-linux-gnu/qt6/bin
        $ENV{QT_ROOT_DIR}/bin
)
if(NOT QT_LRELEASE_EXECUTABLE)
    message(FATAL_ERROR "lrelease (Qt6) not found. Install qt6-tools-dev-tools.")
endif()

# Create custom commands to compile each .ts file to .qm
set(QM_FILES)
foreach(TS_FILE ${TS_FILES})
    # Get the base name (e.g., ost_fr.ts -> ost_fr)
    get_filename_component(TS_BASENAME ${TS_FILE} NAME_WE)
    set(QM_FILE ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/${TS_BASENAME}.qm)

    # Add custom command to generate .qm from .ts
    add_custom_command(
        OUTPUT ${QM_FILE}
        COMMAND ${QT_LRELEASE_EXECUTABLE} ${TS_FILE} -qm ${QM_FILE}
        DEPENDS ${TS_FILE}
        COMMENT "Compiling translation: ${TS_BASENAME}.ts -> ${TS_BASENAME}.qm"
        VERBATIM
    )

    list(APPEND QM_FILES ${QM_FILE})
endforeach()

# Create a custom target that depends on all .qm files
add_custom_target(translations ALL DEPENDS ${QM_FILES})

# OST Server
add_executable(ostserver
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ost.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/indibusclient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/indibusclient.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/globaldatastore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/globaldatastore.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/globaldatastore.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/wshandler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/wshandler.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/logger.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/logger.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translatemanager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translatemanager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/version.hh
    ${CMAKE_CURRENT_SOURCE_DIR}/src/resources.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/translations/translations.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/qzeroconfservice.h
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/qzeroconfglobal.h
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/qzeroconf.h
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/qzeroconfservice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/avahi-qt/qt-watch_p.h
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/avahi-qt/qt-watch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/QtZeroConf/avahiclient.cpp
)
target_link_libraries(ostserver
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::WebSockets
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Xml
    ${avahi-client-lib}
    ${avahi-common-lib}
    Threads::Threads
    z
)
# Ensure translations are compiled before linking ostserver
add_dependencies(ostserver translations)
add_dependencies(ostserver generate_version)

#########################
#### modules libraries ##
#########################
# Base module
#list (APPEND RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/basemodule/basemodule.qrc)
#qt5_add_resources (RCC_SOURCES ${RESOURCES})

add_library(ostbasemodule SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/datastore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/datastore.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dbmanager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dbmanager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/basemodule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/basemodule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/basemodule.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/common.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbase.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementtemplate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementint.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementint.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementstring.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementstring.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementfloat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementfloat.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbool.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbool.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementlight.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementlight.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementimg.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementimg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementvideo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementvideo.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementprg.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementprg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementtime.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementtime.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdatetime.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdatetime.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovbase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovsingle.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovstring.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovint.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovfloat.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertybase.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertybase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertymulti.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertymulti.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyfactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementfactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovfactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyjsondumper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/valuejsondumper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/valuejsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovjsondumper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementjsondumper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/modulejsondumper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/modulejsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementupdate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementupdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2guidelog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2guidelog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2loganalyzer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2loganalyzer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelogadvisor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelogadvisor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/stretch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/stretch.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/bayer.c
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/bayer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dms.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/nan.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/version.hh
)
set(BASE_PUBLIC_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/datastore.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dbmanager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/basemodule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2guidelog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/phd2loganalyzer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ostguidelogadvisor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/stretch.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/bayer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/dms.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/nan.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/common.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementtemplate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementint.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementstring.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementfloat.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementbool.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementlight.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementimg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementvideo.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementprg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementtime.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/element/elementdatetime.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovbase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovsingle.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovstring.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovint.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/listofvalues/lovfloat.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertybase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/model/property/propertymulti.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovfactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovvisitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/propertyjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/valuejsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/lovjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementjsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/modulejsondumper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/utils/elementupdate.h
)
set_target_properties(ostbasemodule PROPERTIES PUBLIC_HEADER "${BASE_PUBLIC_HEADERS}")

target_link_libraries(ostbasemodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Network
    ${CFITSIO_LIBRARIES} ${NOVA_LIBRARIES}
    ${GSL_LIBRARIES} ${ZLIB_LIBRARY}
    Threads::Threads
    z
)
add_dependencies(ostbasemodule generate_version)

# Image sharpness scoring (issue #258 follow-up) - laplacianVarianceSharpness()
# is the only OpenCV call site left in the shared base, so it gets its own
# target instead of forcing core+imgproc into every module process through
# ostbasemodule. Only focus/inspector, the two actual callers, link this.
add_library(ostimagequality SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/imagequality.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/imagequality.h
)
set_target_properties(ostimagequality PROPERTIES PUBLIC_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/libs/imagequality.h")
target_include_directories(ostimagequality PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(ostimagequality PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    opencv_core
    opencv_imgproc
)
add_dependencies(ostimagequality generate_version)

# Solver helper process (issue #277 follow-up) - one spawned per
# imager-capable module instance (see IndiModule::ensureSolverProcess()/
# releaseSolver() in indimodule.cpp), killed on demand so its memory is
# unconditionally reclaimed by the OS instead of relying on malloc_trim()
# inside the main server process. Builds libs/solver.h's real in-process
# StellarSolver wrapper directly into this one executable (issue #259
# eradicated the real library from every other target) rather than a
# separate shared library - nothing else needs it anymore now that
# oststacker's own SepFrameAligner talks to this same process instead of
# linking StellarSolver itself (see sepframealigner.cpp/
# solverhostclient.h), so a dedicated .so would only add a new file this
# dev setup's ldconfig cache would need re-scanning for.
add_executable(ostsolverhost
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhost.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhostprotocol.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solver.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solver.h
)
target_link_libraries(ostsolverhost
    ostbasemodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    StellarSolver::stellarsolver
    Threads::Threads
    z
)
add_dependencies(ostsolverhost generate_version)

# Indi module
#list (APPEND RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/indimodule/indimodule.qrc)
#qt5_add_resources (RCC_SOURCES ${RESOURCES})

add_library(ostindimodule SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/indimodule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/indimodule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/indimodule.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fileio.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fileio.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhostclient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhostclient.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverprofiles.h
)
set(INDI_PUBLIC_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/indimodule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fileio.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhostprotocol.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverhostclient.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/solverprofiles.h
)
set_target_properties(ostindimodule PROPERTIES PUBLIC_HEADER "${INDI_PUBLIC_HEADERS}")

target_link_libraries(ostindimodule
    ostbasemodule
    indiclient
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    ${INDI_LIBRARIES} ${CFITSIO_LIBRARIES} ${NOVA_LIBRARIES}
    ${GSL_LIBRARIES} ${ZLIB_LIBRARY}
    Threads::Threads
    z
)
add_dependencies(ostindimodule generate_version)



# Dummy module
#list (APPEND RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dummy/dummy.qrc)
#qt5_add_resources (RCC_SOURCES ${RESOURCES})

add_library(ostdummy SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dummy/dummy.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dummy/dummy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dummy/dummy.qrc
)

target_link_libraries(ostdummy PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostdummy PRIVATE dummy_LIBRARY)

# Indipanel module
add_library(ostindipanel SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/indipanel/indipanel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/indipanel/indipanel.cpp
)
target_link_libraries(ostindipanel PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostindipanel PRIVATE INDIPANEL_MODULE)

# Focus module
add_library(ostfocus SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/focus/focus.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/focus/focus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/focus/focus.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/focus/polynomialfit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/focus/polynomialfit.h

)
target_link_libraries(ostfocus PRIVATE
    ostindimodule
    ostimagequality
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Scxml
    Qt${QT_VERSION_MAJOR}::StateMachine
    Threads::Threads
    z
)
target_compile_definitions(ostfocus PRIVATE FOCUS_MODULE)

# Sequence module
add_library(ostsequencer SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/sequencer/sequencer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/sequencer/sequencer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/sequencer/sequencer.qrc
)
target_link_libraries(ostsequencer PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Scxml
    Threads::Threads
    z
)
target_compile_definitions(ostsequencer PRIVATE SEQUENCER_MODULE)

# Dark/offset/flat calibration assistant module
add_library(ostdofassistant SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dofassistant/dofassistant.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dofassistant/dofassistant.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/dofassistant/dofassistant.qrc
)
target_link_libraries(ostdofassistant PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostdofassistant PRIVATE DOFASSISTANT_MODULE)

# Guider module
add_library(ostguider SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/guider/guider.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/guider/guider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/guider/startracker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/guider/startracker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/guider/guider.qrc
)
target_link_libraries(ostguider PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::StateMachine
    Threads::Threads
    z
)
target_compile_definitions(ostguider PRIVATE GUIDER_MODULE)

# BlindPEC module - migrated out to ost/ostmodules (alternative guider,
# no particular reason to live in core, see ost/ostmodules#90)

# Inspector module
add_library(ostinspector SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/inspector/inspector.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/inspector/inspector.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/inspector/inspector.qrc
)
target_include_directories(ostinspector PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(ostinspector PRIVATE
    ostindimodule
    ostimagequality
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    opencv_core
    opencv_imgproc
    z
)
target_compile_definitions(ostinspector PRIVATE INSPECTOR_MODULE)

# Navigator module
add_library(ostnavigator SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/navigator/navigator.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/navigator/navigator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/navigator/navigator.qrc
)
target_link_libraries(ostnavigator PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostnavigator PRIVATE NAVIGATOR_MODULE)

# Allsky module
add_library(ostallsky SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/allsky/allsky.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/allsky/allsky.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/allsky/allsky.qrc
)
target_link_libraries(ostallsky PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostallsky PRIVATE ALLSKY_MODULE)

# Planner module
add_library(ostplanner SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/planner/planner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/planner/planner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/planner/planner.qrc
)
target_link_libraries(ostplanner PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostplanner PRIVATE PLANNER_MODULE)

# Polar module
add_library(ostpolar SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/polar/polar.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/polar/polar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/polar/polar.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/polar/rotations.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/polar/rotations.cpp

)
target_link_libraries(ostpolar PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::StateMachine
    Threads::Threads
    z
)
target_compile_definitions(ostpolar PRIVATE POLAR_MODULE)

# Parkmanager module
add_library(ostparkmanager SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/parkmanager/parkmanager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/parkmanager/parkmanager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/parkmanager/parkmanager.qrc
)
target_link_libraries(ostparkmanager PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostparkmanager PRIVATE PARKMANAGER_MODULE)

# Monitor module
add_library(ostmonitor SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/monitor/monitor.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/monitor/monitor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/monitor/monitor.qrc
)
target_link_libraries(ostmonitor PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostmonitor PRIVATE MONITOR_MODULE)

# Meteo module
add_library(ostmeteo SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/meteo/meteo.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/meteo/meteo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/meteo/meteo.qrc
)
target_link_libraries(ostmeteo PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    z
)
target_compile_definitions(ostmeteo PRIVATE METEO_MODULE)

# Stacker module (live stacking - issue #247)
add_library(oststacker SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stacker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stacker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stacker.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackqueue.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackqueue.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/queueworker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/queueworker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/passthroughworker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/ingestworker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/ingestworker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/ingestitem.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackerframe.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackresetsentinel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackworker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/stackworker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/stackaccumulator.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/stackaccumulator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/framealigner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/framealigner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/sepframealigner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/sepframealigner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/opencvframealigner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/opencvframealigner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/saveworker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/stacker/saveworker.cpp
)
target_include_directories(oststacker PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(oststacker PRIVATE
    ostindimodule
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Widgets
    Threads::Threads
    ${OpenCV_LIBS}
    z
)
target_compile_definitions(oststacker PRIVATE STACKER_MODULE)

# Captured once so the "Complete" component (issue #229 - same compiled
# binary + modules, packaged a second time alongside front/'s static
# files, not a dependent of the Runtime component - see
# cmake/cpack/DebianPackage.cmake's own header comment) can reinstall the
# exact same target list below without a second hand-maintained copy that
# could quietly drift out of sync whenever a module is added.
set(OST_RUNTIME_TARGETS
    ostserver
    ostsolverhost
    ostbasemodule ostindimodule
    ostindipanel
    ostimagequality
    ostfocus
    ostsequencer
    ostguider
    ostinspector
    ostnavigator
    ostallsky
    ostplanner
    ostpolar
    ostparkmanager
    ostmonitor
    ostmeteo
    oststacker
    ostdofassistant
)

install(TARGETS ${OST_RUNTIME_TARGETS}
    RUNTIME DESTINATION "/usr/bin"     COMPONENT Runtime
    LIBRARY DESTINATION "/usr/lib"     COMPONENT Runtime
    PUBLIC_HEADER DESTINATION "/usr/include/ost" COMPONENT Development
)

# Same binaries again, under the "Complete" component - see
# cmake/cpack/DebianPackage.cmake. No PUBLIC_HEADER here: a beginner
# installing the all-in-one package has no use for module dev headers.
install(TARGETS ${OST_RUNTIME_TARGETS}
    RUNTIME DESTINATION "/usr/bin" COMPONENT Complete
    LIBRARY DESTINATION "/usr/lib" COMPONENT Complete
)

# Splits debug info out of every OST_RUNTIME_TARGETS binary into its own
# build-id-keyed .debug file (cmake/cpack/ExtractDebugSymbols.cmake),
# packaged separately as ostserver-dbgsym (DebianPackage.cmake's "Debug"
# component) - same effect as Debian's automatic -dbgsym packages, so a
# deployed crash can be debugged without shipping debug info in the
# normal packages. Only meaningful for RelWithDebInfo (the build type
# that actually keeps debug info to begin with) - a plain dev Debug
# build is left untouched, nothing here would strip it.
if(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    set(OST_DEBUG_ROOT "${CMAKE_BINARY_DIR}/debug-root")
    set(_ost_debug_bin_files "")
    foreach(_ost_debug_tgt ${OST_RUNTIME_TARGETS})
        list(APPEND _ost_debug_bin_files "$<TARGET_FILE:${_ost_debug_tgt}>")
    endforeach()
    # $<SEMICOLON> keeps the list intact as ONE command-line argument -
    # a literal ";" there would otherwise be read as separating distinct
    # COMMAND arguments instead of list items for the script to re-split.
    string(REPLACE ";" "$<SEMICOLON>" _ost_debug_bin_files "${_ost_debug_bin_files}")

    add_custom_target(extract_debug_symbols ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OST_DEBUG_ROOT}/usr/lib/debug/.build-id"
        COMMAND ${CMAKE_COMMAND}
            "-DDEBUG_ROOT=${OST_DEBUG_ROOT}"
            "-DBINARIES=${_ost_debug_bin_files}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cpack/ExtractDebugSymbols.cmake"
        DEPENDS ${OST_RUNTIME_TARGETS}
        COMMENT "Splitting debug symbols into build-id-keyed .debug files"
        VERBATIM
    )
endif()

install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/ostserver.service"
    DESTINATION "lib/systemd/system"
    COMPONENT Runtime
)
install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/ostserver.service"
    DESTINATION "lib/systemd/system"
    COMPONENT Complete
)

# Default ostserver.parms content, shared by both postinst scripts (they
# `cp` it instead of each carrying their own copy of the same heredoc -
# was duplicated three times, including in install-latest-complete.sh,
# until Gilles asked "on n'avait pas déjà un squelette quelque part ?").
install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cpack/ostserver.parms.skel"
    DESTINATION "share/ostserver"
    COMPONENT Runtime
)
install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cpack/ostserver.parms.skel"
    DESTINATION "share/ostserver"
    COMPONENT Complete
)

# Generate version.cc at build time (not configure time)
# This ensures version information is always up-to-date with each build

# Create a custom target that always runs

add_custom_target(
    generate_version ALL
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/generate-version.sh"
            "${CMAKE_CURRENT_BINARY_DIR}/version.cc"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/version.cc.in"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/version.cc"
    COMMENT "Generating version.cc from git information..."
    VERBATIM
)

# Add version.cc to sources
list(APPEND SOURCES "${CMAKE_CURRENT_BINARY_DIR}/version.cc" version.hh)

message(STATUS "CMAKE_SOURCE_DIR=${CMAKE_SOURCE_DIR}")
message(STATUS "Version file will be generated at build time: ${CMAKE_CURRENT_BINARY_DIR}/version.cc")

# ---------------------------------------------------------------------------
# Frontend (front/ - issue #229) + Packaging (CPack / Debian)
# ---------------------------------------------------------------------------
include(cmake/Frontend.cmake)

# front-www/'s contents, built by the frontend_www target above (always
# part of the default ALL build, well before CPack's own separate
# packaging step ever runs - see cmake/Frontend.cmake). Complete
# component only (issue #229) - the minimal ostserver package has no use
# for this. Trailing slash on the source path: copy front-www/'s
# *contents* into the destination, not a nested front-www/ directory.
install(
    DIRECTORY "${FRONTEND_WWW_DIR}/"
    DESTINATION "/var/www/pilost"
    COMPONENT Complete
)

include(cmake/cpack/DebianPackage.cmake)
include(cmake/cpack/RpmPackage.cmake)
# Single include(CPack) for every generator (issue #230) - see
# DebianPackage.cmake's own trailing comment for why this isn't called
# from either of those two files directly.
include(CPack)

#get_cmake_property(_variableNames VARIABLES)
#list (SORT _variableNames)
#foreach (_variableName ${_variableNames})
#    message(STATUS "${_variableName}=${${_variableName}}")
#endforeach()

