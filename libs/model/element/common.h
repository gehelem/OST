/**
 * @file common.h
 * @brief Common enumerations, structures, and types for OST element system
 * @author OST Development Team
 * @version 1.0
 *
 * This file defines all common types, enumerations, and data structures used
 * throughout the OST element and property system. Includes:
 * - State and status enumerations (State, LogLevel, SliderRule, SwitchsRule)
 * - Data structures for specialized elements (ImgData, VideoData, MsgData, PrgData)
 * - Graph configuration types (GraphType, GraphDefs)
 * - Conversion utility functions
 */

#ifndef COMMON_VALUE_h_
#define COMMON_VALUE_h_

#include <QtCore>



namespace  OST
{


/**
 * @enum State
 * @brief Runtime state enumeration for properties, elements, and operations
 *
 * State represents the current status of operations, properties, or elements.
 * Used by PropertyBase::state() and ElementLight for visual status indicators.
 *
 * Frontend typically displays these states as colored indicators:
 * - Idle: Gray (inactive, not running)
 * - Ok: Green (success, ready, completed)
 * - Busy: Yellow/Orange (working, in progress)
 * - Error: Red (failure, problem detected)
 *
 * Similar to INDI protocol IPState enumeration.
 *
 * @see PropertyBase::state()
 * @see ElementLight
 */
typedef enum
{
    Idle = 0, /*!< Inactive or waiting state */
    Ok,       /*!< Success or ready state */
    Busy,     /*!< Working or in-progress state */
    Error     /*!< Failure or error state */
} State;

/**
 * @brief Convert integer to State enum
 * @param val Integer value (0-3)
 * @return Corresponding State value
 *
 * Conversion table: 0=Idle, 1=Ok, 2=Busy, 3=Error
 * Invalid values default to Idle with debug warning.
 */
inline State IntToState(int val )
{
    if (val == 0) return Idle;
    if (val == 1) return Ok;
    if (val == 2) return Busy;
    if (val == 3) return Error;
    qDebug() << "Cant convert " << val << " to OST::State (0-3) - defaults to Idle";
    return Idle;
}

/**
 * @brief Convert State enum to integer
 * @param val State value
 * @return Corresponding integer (0-3)
 *
 * Used for serialization and database storage.
 */
inline int StateToInt(State val )
{
    if (val == Idle) return 0;
    if (val == Ok) return 1;
    if (val == Busy) return 2;
    if (val == Error) return 3;
    qDebug() << "StateToInt Cant convert state - return State::Error";
    return 3;
}

/**
 * @enum SwitchsRule
 * @brief Boolean element coordination rule for radio/checkbox behavior
 *
 * Defines how multiple boolean elements in a property interact with each other.
 * Used by PropertyMulti::setRule() to control boolean element behavior.
 *
 * @see PropertyMulti::setRule()
 * @see ElementBool
 */
typedef enum
{
    OneOfMany = 0,  /*!< Exactly one must be true (radio buttons) */
    AtMostOne,      /*!< Zero or one can be true (optional radio) */
    Any             /*!< No constraint (independent checkboxes) */
} SwitchsRule;

/**
 * @brief Convert integer to SwitchsRule enum
 * @param val Integer value (0-2)
 * @return Corresponding SwitchsRule value
 *
 * Conversion table: 0=OneOfMany, 1=AtMostOne, 2=Any
 * Invalid values default to Any with debug warning.
 */
inline SwitchsRule IntToRule(int val )
{
    if (val == 0) return OneOfMany;
    if (val == 1) return AtMostOne;
    if (val == 2) return Any;
    qDebug() << "Cant convert " << val << " to OST::SwitchsRule (0-2) - defaults to any";
    return Any;
}

/**
 * @enum SliderRule
 * @brief Slider display mode for numeric elements
 *
 * Controls whether and how numeric elements display slider UI in frontend.
 * Used by ElementTemplateNumeric::setSlider().
 *
 * @see ElementTemplateNumeric::setSlider()
 * @see ElementInt
 * @see ElementFloat
 */
typedef enum
{
    SliderNone = 0,      /*!< No slider, use spinbox/textfield only */
    SliderOnly,          /*!< Slider only, no numeric input */
    SliderAndValue       /*!< Slider with adjacent numeric input */
} SliderRule;

/**
 * @brief Convert integer to SliderRule enum
 * @param val Integer value (0-2)
 * @return Corresponding SliderRule value
 *
 * Conversion table: 0=SliderNone, 1=SliderOnly, 2=SliderAndValue
 * Invalid values default to SliderNone with debug warning.
 */
inline SliderRule IntToSlider(int val )
{
    if (val == 0) return SliderNone;
    if (val == 1) return SliderOnly;
    if (val == 2) return SliderAndValue;
    qDebug() << "Cant convert " << val << " to OST::SliderRule (0-2) - defaults to SliderNone";
    return SliderNone;
}

/**
 * @enum LogLevel
 * @brief Log message severity level enumeration
 *
 * Defines severity levels for log messages, notifications, and console output.
 * Used throughout OST for logging, ElementMessage, and message signal handlers.
 *
 * Frontend/Console displays with color coding:
 * - Debug: Gray (verbose debug information)
 * - Info: Normal/white text (informational messages)
 * - Warning: Yellow/orange text (non-critical issues)
 * - Error: Red text (critical problems)
 * - Critical: Red bold (severe system errors)
 *
 * @see Logger
 * @see ElementMessage
 * @see MsgData
 * @see PropertyBase::sendInfo()
 * @see PropertyBase::sendWarning()
 * @see PropertyBase::sendError()
 */
enum class LogLevel
{
    Debug = 0,      /*!< Debug/verbose information (lowest priority) */
    Info = 1,       /*!< Informational message (normal priority) */
    Warning = 2,    /*!< Warning message (non-critical issue) */
    Error = 3,      /*!< Error message (critical problem) */
    Critical = 4    /*!< Critical error (severe system failure) */
};

/**
 * @struct PendingLogMessage
 * @brief One log call buffered before its own signal has a first listener (issue #226)
 *
 * ElementBase, PropertyBase and Datastore can all log from inside their
 * own constructor (or anything called from it), before the relay
 * connect() that forwards the signal to the next level up - that
 * connect always runs later, once the object is fully built and handed
 * back to its caller. A signal with no receivers yet drops the call
 * silently, so each of those three buffers it here instead and flushes
 * once its first listener connects.
 */
struct PendingLogMessage
{
    LogLevel level;
    QString message;
    QVariantList args;
    QString context; // only used by Datastore::logSignal, empty elsewhere
};

/**
 * @enum LovScope
 * @brief Scope of a global LOV — determines who is responsible for its content
 *
 * Module: the LOV is owned and populated by the module itself.
 * Controller: the LOV is owned and populated by the controller.
 * The frontend uses this to know where to look up the LOV by name.
 */
enum class LovScope
{
    Module = 0,  /*!< LOV is managed by the module */
    Controller   /*!< LOV is managed by the controller */
};

/**
 * @struct ModuleStatus
 * @brief Module status information structure
 *
 * Contains status information for module-level state tracking and communication.
 * Used in module event exchanges and status queries.
 *
 * @see Basemodule
 */
typedef struct ModuleStatus
{
    State state = Idle;      /*!< Current module state */
    QDateTime ts;            /*!< Timestamp of status update */
    QString message;         /*!< Status message text */
} ModuleStatus;


enum class EvType
{
    zz = 0,    /*!< no dump       */
    aa,        /*!< dump all module data */
    ap,        /*!< dump all property data */
    av,        /*!< dump all values/grids/min/max */
    pr,        /*!< dump all values/grids/min/max - hasprofile=true */
    ee,        /*!< set one element value */
    ea,        /*!< set all elements values (prop level) */
    ev,        /*!< set one element value/min/max/format */
    el,        /*!< one element's own local lov changed (decorative, never marks a profile dirty - see Basemodule::onDatastoreEvent) */
    ps,        /*!< only property state */
    gc,        /*!< grid new line */
    gu,        /*!< grid update line  */
    gd,        /*!< grid delete line  */
    gr,        /*!< grid reset */
    lc,        /*!< lov create */
    lu,        /*!< lov udpate */
    ld,        /*!< lov delete */
    dp,        /*!< delete/remove property */
    de,        /*!< delete/remove element  */
    dm,        /*!< delete/remove module   */
    am,        /*!< add module   */
    fs,        /*!< profile saved */
    fl,        /*!< profile loaded */
    fc,        /*!< profile changed */
    uc,        /*!< update controller data */
    qa,        /*!< answer to another module's query (see onModuleQuery) */
    xx,        /*!< client ping acknowledgement */
};
inline QString EvToString(EvType ev)
{
    switch (ev)
    {
        case OST::EvType::zz:
            return "zz-no dump";
        case OST::EvType::xx:
            return "xx";
        case OST::EvType::aa:
            return "aa-dump all data";
        case OST::EvType::ap:
            return "ap-dump all property data";
        case OST::EvType::av:
            return "av-dump profile data";
        case OST::EvType::ee:
            return "ee";
        case OST::EvType::ea:
            return "ea";
        case OST::EvType::ev:
            return "ev-set one element value/min/max/format ";
        case OST::EvType::el:
            return "el-one element's own local lov changed";
        case OST::EvType::ps:
            return "ps-only property state";
        case OST::EvType::gc:
            return "gc-grid new line ";
        case OST::EvType::gu:
            return "gu-grid update line";
        case OST::EvType::gd:
            return "gd-grid delete line";
        case OST::EvType::gr:
            return "gr-grid reset";
        case OST::EvType::lc:
            return "lc-lov create";
        case OST::EvType::lu:
            return "lu-lov update";
        case OST::EvType::ld:
            return "ld-lov delete";
        case OST::EvType::dp:
            return "dp-delete/remove property";
        case OST::EvType::de:
            return "de-delete/remove element";
        case OST::EvType::dm:
            return "dm-delete/remove module";
        case OST::EvType::am:
            return "am-add module";
        case OST::EvType::fs:
            return "fs-profile saved";
        case OST::EvType::fl:
            return "fl-profile loaded";
        case OST::EvType::fc:
            return "fc-profile changed";
        case OST::EvType::uc:
            return "uc-update controller data";
        case OST::EvType::qa:
            return "qa-query answer";
        default:
            return "unknown:" + QString::number(static_cast<int>(ev));
    }
}
enum class ExtEvType
{
    ZZ = 0,    /*!< invalid request */
    XX,        /*!< client ping */
    DU,        /*!< request dump */
    DP,        /*!< request property dump */
    LO,        /*!< login request */
    IL,        /*!< set client language request */
    FS,        /*!< folder select */
    FA,        /*!< toggle a webroot item in/out of the export selection */
    FC,        /*!< clear the export selection */
    FZ,        /*!< zip the current export selection, as a new job */
    ML,        /*!< Load module */
    MK,        /*!< Kill module */
    PL,        /*!< Load profile */
    PS,        /*!< Save profile */
    QY,        /*!< Query another module (generic request/answer, see onModuleQuery) */
    CL,        /*!< Load configuration */
    CS,        /*!< Save configuration*/
    CD,        /*!< Delete configuration */
    CE,        /*!< Create an empty configuration */
    CA,        /*!< Add/update one module entry of a stored configuration */
    CK,        /*!< Remove one module entry of a stored configuration */
    CU,        /*!< Update the equipment/optics setup of a stored configuration */
    SV,        /*!< set a value of a property */
    SA,        /*!< set all values of a property */
    GC,        /*!< grid new line */
    GU,        /*!< grid update line  */
    GF,        /*!< grid fetch line  */
    GD,        /*!< grid delete line  */
    GR,        /*!< grid reset */
    GH,        /*!< grid line up ("Haut")*/
    GB,        /*!< grid line down ("Bas") */
    I1,        /*!< property preicon1 */
    I2,        /*!< property preicon2 */
    I3,        /*!< property posticon1 */
    I4,        /*!< property posticon2 */
    J1,        /*!< element preicon */
    J2,        /*!< element posticon */
    YA,        /*!< Embedded Indi server : start server  */
    YZ,        /*!< Embedded Indi server : stop  server  */
    YL,        /*!< Embedded Indi server : load driver  */
    YR,        /*!< Embedded Indi server : reload driver  */
    YS,        /*!< Embedded Indi server : stop driver */
    YC,        /*!< Embedded Indi server : connect device */
    YD,        /*!< Embedded Indi server : disconnect device */
    YT,        /*!< Embedded Indi server : kill a raw OS-level indiserver/indi_* process (diagnostic) */
    YX,        /*!< Embedded Indi server : scan connected USB hardware and start matching drivers */
    YQ,        /*!< Embedded Indi server : list connected USB-serial devices for manual pairing */
    YW,        /*!< Embedded Indi server : confirm a USB-serial device <-> driver pairing */
    YV,        /*!< Embedded Indi server : remove a USB-serial device <-> driver pairing */
    YE,        /*!< Embedded Indi server : start the drivers of an equipment rig and connect its devices */
    YF,        /*!< Embedded Indi server : stop the drivers of an equipment rig */
    MR,        /*!< Rescan module libraries */
    LP,        /*!< purge logged messages from one or more emitters */
};
inline QString ExtEvToString(ExtEvType ev)
{
    switch (ev)
    {
        case OST::ExtEvType::ZZ:
            return "ZZ";
        case OST::ExtEvType::XX:
            return "XX";
        case OST::ExtEvType::DU:
            return "DU";
        case OST::ExtEvType::DP:
            return "DP";
        case OST::ExtEvType::LO:
            return "LO";
        case OST::ExtEvType::IL:
            return "IL";
        case OST::ExtEvType::FS:
            return "FS";
        case OST::ExtEvType::FA:
            return "FA";
        case OST::ExtEvType::FC:
            return "FC";
        case OST::ExtEvType::FZ:
            return "FZ";
        case OST::ExtEvType::ML:
            return "ML";
        case OST::ExtEvType::MK:
            return "MK";
        case OST::ExtEvType::PL:
            return "PL";
        case OST::ExtEvType::PS:
            return "PS";
        case OST::ExtEvType::QY:
            return "QY";
        case OST::ExtEvType::CL:
            return "CL";
        case OST::ExtEvType::CS:
            return "CS";
        case OST::ExtEvType::CD:
            return "CD";
        case OST::ExtEvType::CE:
            return "CE";
        case OST::ExtEvType::CA:
            return "CA";
        case OST::ExtEvType::CK:
            return "CK";
        case OST::ExtEvType::CU:
            return "CU";
        case OST::ExtEvType::SV:
            return "SV";
        case OST::ExtEvType::SA:
            return "SA";
        case OST::ExtEvType::GC:
            return "GC";
        case OST::ExtEvType::GU:
            return "GU";
        case OST::ExtEvType::GF:
            return "GF";
        case OST::ExtEvType::GD:
            return "GD";
        case OST::ExtEvType::GR:
            return "GR";
        case OST::ExtEvType::GH:
            return "GH";
        case OST::ExtEvType::GB:
            return "GB";
        case OST::ExtEvType::I1:
            return "I1";
        case OST::ExtEvType::I2:
            return "I2";
        case OST::ExtEvType::I3:
            return "I3";
        case OST::ExtEvType::I4:
            return "I4";
        case OST::ExtEvType::J1:
            return "J1";
        case OST::ExtEvType::J2:
            return "J2";
        case OST::ExtEvType::YA:
            return "YA";
        case OST::ExtEvType::YZ:
            return "YZ";
        case OST::ExtEvType::YL:
            return "YL";
        case OST::ExtEvType::YR:
            return "YR";
        case OST::ExtEvType::YS:
            return "YS";
        case OST::ExtEvType::YC:
            return "YC";
        case OST::ExtEvType::YD:
            return "YD";
        case OST::ExtEvType::YT:
            return "YT";
        case OST::ExtEvType::YX:
            return "YX";
        case OST::ExtEvType::YQ:
            return "YQ";
        case OST::ExtEvType::YW:
            return "YW";
        case OST::ExtEvType::YV:
            return "YV";
        case OST::ExtEvType::YE:
            return "YE";
        case OST::ExtEvType::YF:
            return "YF";
        case OST::ExtEvType::MR:
            return "MR";
        case OST::ExtEvType::LP:
            return "LP";
        default:
            return "unknown ExtEvType:" + QString::number(static_cast<int>(ev));
    }
}
typedef struct ExtEvent
{
    ExtEvType ev = ExtEvType::ZZ;   /*!< External event type*/
    QJsonObject data;               /*!< External event data */
    QString mod;                    /*!< specific to intermodules requests */
    QString prpkey;                 /*!< controller updates this if needed : no control is done, just for easier and later usage in basemodule on so on */
    QString eltkey;                 /*!< ^ ^ */
    QString lovkey;                 /*!< ^ ^ */
    int line;                       /*!< ^ ^ */

} ExtEvent;

inline ExtEvType StrToExtEvent(QString s)
{
    if (s == "XX") return  ExtEvType::XX;
    if (s == "DU") return  ExtEvType::DU;
    if (s == "DP") return  ExtEvType::DP;
    if (s == "LO") return  ExtEvType::LO;
    if (s == "IL") return  ExtEvType::IL;
    if (s == "FS") return  ExtEvType::FS;
    if (s == "FA") return  ExtEvType::FA;
    if (s == "FC") return  ExtEvType::FC;
    if (s == "FZ") return  ExtEvType::FZ;
    if (s == "ML") return  ExtEvType::ML;
    if (s == "MK") return  ExtEvType::MK;
    if (s == "PL") return  ExtEvType::PL;
    if (s == "PS") return  ExtEvType::PS;
    if (s == "CL") return  ExtEvType::CL;
    if (s == "CS") return  ExtEvType::CS;
    if (s == "CD") return  ExtEvType::CD;
    if (s == "CE") return  ExtEvType::CE;
    if (s == "CA") return  ExtEvType::CA;
    if (s == "CK") return  ExtEvType::CK;
    if (s == "CU") return  ExtEvType::CU;
    if (s == "SV") return  ExtEvType::SV;
    if (s == "SA") return  ExtEvType::SA;
    if (s == "GC") return  ExtEvType::GC;
    if (s == "GU") return  ExtEvType::GU;
    if (s == "GF") return  ExtEvType::GF;
    if (s == "GD") return  ExtEvType::GD;
    if (s == "GR") return  ExtEvType::GR;
    if (s == "GH") return  ExtEvType::GH;
    if (s == "GB") return  ExtEvType::GB;
    if (s == "I1") return  ExtEvType::I1;
    if (s == "I2") return  ExtEvType::I2;
    if (s == "I3") return  ExtEvType::I3;
    if (s == "I4") return  ExtEvType::I4;
    if (s == "J1") return  ExtEvType::J1;
    if (s == "J2") return  ExtEvType::J2;
    if (s == "YA") return  ExtEvType::YA;
    if (s == "YZ") return  ExtEvType::YZ;
    if (s == "YL") return  ExtEvType::YL;
    if (s == "YR") return  ExtEvType::YR;
    if (s == "YS") return  ExtEvType::YS;
    if (s == "YC") return  ExtEvType::YC;
    if (s == "YD") return  ExtEvType::YD;
    if (s == "YT") return  ExtEvType::YT;
    if (s == "YX") return  ExtEvType::YX;
    if (s == "YQ") return  ExtEvType::YQ;
    if (s == "YW") return  ExtEvType::YW;
    if (s == "YV") return  ExtEvType::YV;
    if (s == "YE") return  ExtEvType::YE;
    if (s == "YF") return  ExtEvType::YF;
    if (s == "MR") return  ExtEvType::MR;
    if (s == "LP") return  ExtEvType::LP;
    return  ExtEvType::ZZ;
}

/**
 * @brief Signal type emitted during value update
 *
 * Allows controlling the notification level during setValue().
 * Used to optimize WebSocket communications by grouping
 * multiple updates into a single message.
 *
 * Usage example:
 * @code
 * element1->setValue(val1, SignalType::Silent);    // No signal
 * element2->setValue(val2, SignalType::Silent);    // No signal
 * element3->setValue(val3, SignalType::AllValues); // Signal with all values
 * @endcode
 */
enum class SignalType
{
    Silent = 0,   /*!< No signal emitted (silent update) */
    Value,        /*!< valueChanged signal for this element only (default behavior) */
    AllValues,    /*!< Signal with all property element values */
    Property      /*!< Signal with complete property content (values + metadata) */
};

/**
 * @brief Convert integer to LogLevel enum
 * @param val Integer value (0-4)
 * @return Corresponding LogLevel value
 *
 * Conversion table: 0=Debug, 1=Info, 2=Warning, 3=Error, 4=Critical
 * Invalid values default to Info with debug warning.
 */
inline LogLevel IntToLogLevel(int val)
{
    if (val == 0) return LogLevel::Debug;
    if (val == 1) return LogLevel::Info;
    if (val == 2) return LogLevel::Warning;
    if (val == 3) return LogLevel::Error;
    if (val == 4) return LogLevel::Critical;
    qDebug() << "Cant convert " << val << " to OST::LogLevel (0-4) - defaults to Info";
    return LogLevel::Info;
}

/**
 * @brief Convert LogLevel enum to integer
 * @param val LogLevel value
 * @return Corresponding integer (0-4)
 *
 * Used for serialization and comparison.
 */
inline int LogLevelToInt(LogLevel val)
{
    return static_cast<int>(val);
}

/**
 * @struct MsgData
 * @brief Message data structure for ElementMessage
 *
 * Contains all information for a timestamped log message.
 * Used by ElementMessage to display messages with severity levels.
 *
 * @see ElementMessage
 * @see LogLevel
 */
typedef struct MsgData
{
    LogLevel level = LogLevel::Info;   /*!< Message severity level */
    QDateTime ts;                      /*!< Message timestamp */
    QString message;                   /*!< Message text content */
} MsgData;

/**
 * @struct PrgData
 * @brief Progress data structure for ElementPrg
 *
 * Contains progress information for progress bars and activity indicators.
 * Used by ElementPrg to display operation progress with dynamic labels.
 *
 * @see ElementPrg
 * @see PrgType
 */
typedef struct PrgData
{
    QString dynlabel = "";   /*!< Dynamic status label text */
    double  value = 0;       /*!< Progress percentage (0.0-100.0) */
} PrgData;
// Lets ElementTemplateNotNumeric<PrgData>::setValue() (elementtemplate.h,
// HasNotEqual<T>/valueActuallyChanged()) suppress a redundant push when
// neither field actually changed, same as every other element type.
inline bool operator==(const PrgData &a, const PrgData &b)
{
    return a.dynlabel == b.dynlabel && a.value == b.value;
}
inline bool operator!=(const PrgData &a, const PrgData &b)
{
    return !(a == b);
}

/**
 * @struct ImgData
 * @brief Image data structure for ElementImg
 *
 * Comprehensive image metadata structure for astronomical images.
 * Contains URLs for different formats, statistics, solver data, and histograms.
 * Used by ElementImg to display and analyze astronomical images (FITS, JPEG, etc.).
 *
 * Statistics are provided per channel (R, G, B for RGB images, single channel for mono).
 *
 * @see ElementImg
 */
typedef struct ImgData
{
    QString mUrlJpeg = "";              /*!< URL path to JPEG preview version */
    QString mUrlFits = "";              /*!< URL path to FITS original file */
    QString mUrlOverlay = "";           /*!< URL path to overlay image (annotations, stars, etc.) */
    QString mUrlThumbnail = "";         /*!< URL path to thumbnail version */
    QVector<QString> mAlternates;       /*!< URLs to alternate versions/formats */
    double min[3] = {0}, max[3] = {0};  /*!< Minimum and maximum R,G,B pixel values */
    double mean[3] = {0};               /*!< Average R,G,B pixel values */
    double stddev[3] = {0};             /*!< Standard deviation of R,G,B pixel values */
    double median[3] = {0};             /*!< Median R,G,B pixel values */
    double SNR { 0 };                   /*!< Signal to noise ratio */
    uint32_t dataType { 0 };            /*!< FITS data type (TBYTE, TUSHORT, TULONG, TFLOAT, TLONGLONG, TDOUBLE) */
    int bytesPerPixel { 1 };            /*!< Bytes per pixel (size of dataType) */
    int ndim { 2 };                     /*!< Number of dimensions (typically 2 for images) */
    int64_t size { 0 };                 /*!< File size in bytes */
    uint32_t samples_per_channel { 0 }; /*!< Total pixels per channel (width × height) */
    uint16_t width { 0 };               /*!< Image width in pixels */
    uint16_t height { 0 };              /*!< Image height in pixels */
    uint8_t channels { 1 };             /*!< Number of color channels (1=mono, 3=RGB) */
    double HFRavg{ 0 };                 /*!< Average Half-Flux Radius (focus quality metric) */
    double HFRavgDev{ 0 };              /*!< Average deviation Half-Flux Radius (HFR RMS dev)*/
    double starsCount{ 0 };             /*!< Number of detected stars */
    bool isSolved = false;              /*!< Whether plate solving succeeded */
    double solverRA{ 0 };               /*!< Solved Right Ascension (hours, same convention as the mount's own RA) */
    double solverDE{ 0 };               /*!< Solved Declination (degrees) */
    double solverOrientation{ 0 };      /*!< Solver image orientation: angle from North to image up (degrees) */
    double solverPixscale{ 0 };         /*!< Solver-measured pixel scale (arcsec/pixel) - only meaningful when isSolved */
    double solverFieldWidth{ 0 };       /*!< Solver-measured field width (arcminutes) - only meaningful when isSolved */
    double solverFieldHeight{ 0 };      /*!< Solver-measured field height (arcminutes) - only meaningful when isSolved */
    bool solverFlipped = false;         /*!< Whether the solved image is mirrored relative to the sky (derived from
                                              StellarSolver's Parity, independent of rotation/orientation) - only
                                              meaningful when isSolved */
    double sampling{ 0 };               /*!< Nominal pixel scale (arcsec/pixel), from optic focal length/reducer and the
                                              camera's pixel size - see IndiModule::getSampling(). Always available once
                                              a camera+optic are configured, independent of any solve. */
    QVector<double> histogram[3];       /*!< Histogram data for R,G,B channels */
} ImgData;
// Same reasoning as PrgData's own operator==/!= above. The plain-array
// fields (min/max/mean/stddev/median/histogram, all indexed 0..2) have
// no built-in comparison, unlike QString/QVector/the scalar fields.
inline bool operator==(const ImgData &a, const ImgData &b)
{
    for (int i = 0; i < 3; i++)
    {
        if (a.min[i] != b.min[i] || a.max[i] != b.max[i] || a.mean[i] != b.mean[i]
                || a.stddev[i] != b.stddev[i] || a.median[i] != b.median[i]
                || a.histogram[i] != b.histogram[i])
            return false;
    }
    return a.mUrlJpeg == b.mUrlJpeg && a.mUrlFits == b.mUrlFits && a.mUrlOverlay == b.mUrlOverlay
           && a.mUrlThumbnail == b.mUrlThumbnail && a.mAlternates == b.mAlternates
           && a.SNR == b.SNR && a.dataType == b.dataType && a.bytesPerPixel == b.bytesPerPixel
           && a.ndim == b.ndim && a.size == b.size && a.samples_per_channel == b.samples_per_channel
           && a.width == b.width && a.height == b.height && a.channels == b.channels
           && a.HFRavg == b.HFRavg && a.HFRavgDev == b.HFRavgDev && a.starsCount == b.starsCount
           && a.isSolved == b.isSolved && a.solverRA == b.solverRA && a.solverDE == b.solverDE
           && a.solverOrientation == b.solverOrientation && a.solverPixscale == b.solverPixscale
           && a.solverFieldWidth == b.solverFieldWidth && a.solverFieldHeight == b.solverFieldHeight
           && a.solverFlipped == b.solverFlipped && a.sampling == b.sampling;
}
inline bool operator!=(const ImgData &a, const ImgData &b)
{
    return !(a == b);
}

/**
 * @brief Convert QVariantMap to ImgData structure
 * @param m QVariantMap containing image data fields
 * @return ImgData structure (partially populated)
 *
 * @note Currently only extracts urljpeg field. Full implementation would
 *       extract all fields from map.
 */
inline ImgData QVariantMapToImgData(QVariantMap m)
{
    ImgData i;
    if (m.contains("urljpeg")) i.mUrlJpeg = m["urljpeg"].toString();
    return i;
}

/**
 * @struct VideoData
 * @brief Video data structure for ElementVideo
 *
 * Simple video metadata structure containing URL path to video file or stream.
 * Used by ElementVideo for video stream display and playback.
 *
 * @see ElementVideo
 */
typedef struct VideoData
{
    QString url = "";  /*!< URL path to video file or stream (e.g., MJPEG, MP4, WebM) */
} VideoData;
// Same reasoning as PrgData's own operator==/!= above.
inline bool operator==(const VideoData &a, const VideoData &b)
{
    return a.url == b.url;
}
inline bool operator!=(const VideoData &a, const VideoData &b)
{
    return !(a == b);
}

/**
 * @brief Convert VideoData structure to QVariantMap
 * @param d VideoData structure
 * @return QVariantMap containing video data fields
 *
 * Used for serialization to JSON/WebSocket.
 */
inline QVariantMap VideoDataToVariantMap(VideoData d)
{
    QVariantMap m;
    m["url"] = d.url;
    return m;
}

/**
 * @brief Convert QVariantMap to VideoData structure
 * @param m QVariantMap containing video data fields
 * @return VideoData structure
 *
 * Used for deserialization from JSON/WebSocket.
 */
inline VideoData VariantMapToVideoData(QVariantMap m)
{
    VideoData v;
    if (m.contains("url")) v.url = m["url"].toString();
    return v;
}

/**
 * @enum GraphType
 * @brief Graph visualization type enumeration
 *
 * Defines the type of graph/chart to display for grid data visualization.
 * Used by PropertyMulti::setGraphDefs() to configure chart rendering in frontend.
 *
 * @see PropertyMulti::setGraphDefs()
 * @see GraphDefs
 */
typedef enum
{
    none, /*!< No graph (default, or conversion error) */
    XY,   /*!< Basic X-Y scatter/line graph */
    DY,   /*!< Date/time-based graph (X axis is timestamps) */
    PHD,  /*!< PHD2-style guiding graph (RA/Dec drift plot) */
    SXY,  /*!< X-Y graph with multiple series (mixed data sets) */
    SDY,  /*!< Date/time graph with multiple series */
} GraphType;

/**
 * @brief Convert GraphType enum to string
 * @param val GraphType value
 * @return String representation ("XY", "DY", "PHD", "SXY", "SDY", "none")
 *
 * Used for serialization to JSON/frontend.
 */
inline QString GraphTypeToString(GraphType val )
{
    if (val == none) return "none";
    if (val == XY) return "XY";
    if (val == DY) return "DY";
    if (val == PHD) return "PHD";
    if (val == SXY) return "SXY";
    if (val == SDY) return "SDY";
    qDebug() << "GraphTypeToString Cant convert type - return 'none' ";
    return "none";
}

/**
 * @brief Convert string to GraphType enum
 * @param val String representation
 * @return Corresponding GraphType value
 *
 * Used for deserialization from JSON/configuration.
 * Invalid strings return 'none' with debug warning.
 */
inline GraphType StringToGraphType(QString val)
{
    if (val == "none") return none;
    if (val == "XY") return XY;
    if (val == "DY") return DY;
    if (val == "PHD") return PHD;
    if (val == "SXY") return SXY;
    if (val == "SDY") return SDY;
    qDebug() << "StringToGraphType Cant convert type " << val << " - return 'none' ";
    return none;

}

/**
 * @struct GraphDefs
 * @brief Graph configuration structure
 *
 * Defines graph visualization settings for property grids.
 * Used by PropertyMulti to configure Chart.js graphs in frontend.
 *
 * The params map contains graph-specific configuration:
 * - "X": Column key for X axis data
 * - "Y": Column key for Y axis data (or comma-separated keys for multiple series)
 * - "title": Graph title
 * - Other chart.js configuration options
 *
 * @par Example:
 * @code
 * GraphDefs defs;
 * defs.type = GraphType::XY;
 * defs.params["X"] = "focpos";
 * defs.params["Y"] = "loopHFRavg";
 * defs.params["title"] = "Focus Curve";
 * property->setGraphDefs(defs);
 * @endcode
 *
 * @see PropertyMulti::setGraphDefs()
 * @see GraphType
 */
typedef struct GraphDefs
{
    GraphType type = none;              /*!< Graph visualization type */
    QVariantMap params = QVariantMap(); /*!< Graph configuration parameters */
} GraphDefs;

/**
 * @enum PrgType
 * @brief Progress indicator display type
 *
 * Defines how progress elements are displayed in frontend.
 * Used by ElementPrg::setPrgType().
 *
 * @see ElementPrg
 * @see PrgData
 */
typedef enum
{
    bar,      /*!< Progress bar (determinate, shows percentage 0-100) */
    spinner   /*!< Spinner/activity indicator (indeterminate, no percentage) */
} PrgType;

// Helper function to increment all placeholder numbers in message
// Example: "value %1 max %2" becomes "value %2 max %3"
inline QString incrementPlaceholders(const QString &msg)
{
    QString result = msg;
    // Replace from highest to lowest to avoid conflicts (e.g., %1→%2 shouldn't affect original %2)
    for (int i = 99; i >= 1; --i)
    {
        QString oldPlaceholder = QString("%%1").arg(i);
        QString newPlaceholder = QString("%%1").arg(i + 1);
        result = result.replace(oldPlaceholder, newPlaceholder);
    }
    return result;
}



}

Q_DECLARE_METATYPE(OST::EvType)
Q_DECLARE_METATYPE(OST::LogLevel)


#endif


