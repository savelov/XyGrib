/**********************************************************************
XyGrib: meteorological GRIB file viewer
***********************************************************************/

#ifndef PRECIPTYPE_H
#define PRECIPTYPE_H

#include <QCoreApplication>
#include <QRgb>
#include <QString>
#include <vector>

// Precipitation type at the ground (data type GRB_PRV_PRECIP_TYPE), the
// same for every model. The values are the class codes of RADARXS's
// hydrometeor classification at the ground (HCLASS, radar-wms hclass_style),
// with the same colours, so that a model map and a radar map read alike.
// Made from:
// - ECMWF IFS ptype (WMO code table 4.201)
// - DWD ICON ww (present weather, WMO code table 4677 as DWD uses it)
class PrecipType
{
    Q_DECLARE_TR_FUNCTIONS(PrecipType)
public:
    enum Code {
        NONE = 0,               // no precipitation
        DRIZZLE = 2,            // DZ
        RAIN = 3,               // RA
        HEAVY_RAIN = 4,         // +RA
        RAIN_SNOW = 6,          // RASN: wet snow, rain and snow
        SNOW = 7,               // SN
        GRAUPEL = 9,            // GS: graupel, small hail, ice pellets
        HAIL = 10,              // GR
        FREEZING_RAIN = 11,     // FZRA
        FREEZING_DRIZZLE = 12   // FZDZ
    };
    static const std::vector<int> &codes ();        // in legend order
    static int fromEcmwfPtype (int ptype);           // -1: unknown value
    static int fromWw (int ww);                      // -1: unknown value
    static QString abbreviation (int code);          // METAR, e.g. "FZRA"
    static QString name (int code);                  // translated
    static QRgb color (int code);                    // transparent for NONE
};

#endif
