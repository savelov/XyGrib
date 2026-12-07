/**********************************************************************
XyGrib: meteorological GRIB file viewer
***********************************************************************/

#include "PrecipType.h"

const std::vector<int> &PrecipType::codes ()
{
    static const std::vector<int> c = { NONE, DRIZZLE, RAIN, HEAVY_RAIN, RAIN_SNOW, SNOW,
                                        GRAUPEL, HAIL, FREEZING_RAIN, FREEZING_DRIZZLE };
    return c;
}

int PrecipType::fromEcmwfPtype (int p)
{
    // WMO code table 4.201 (ECMWF parameter 260015)
    switch (p) {
        case 0:  return NONE;
        case 1:  return RAIN;
        case 3:  return FREEZING_RAIN;
        case 5:  return SNOW;
        case 6:  return RAIN_SNOW;          // wet snow
        case 7:  return RAIN_SNOW;          // mixture of rain and snow
        case 8:  return GRAUPEL;            // ice pellets
        case 9:  return GRAUPEL;
        case 10: return HAIL;
        case 11: return DRIZZLE;
        case 12: return FREEZING_DRIZZLE;
        default: return -1;
    }
}

int PrecipType::fromWw (int ww)
{
    // WMO code table 4677 (present weather), the values ICON's ww takes
    if (ww >= 0 && ww <= 49)  return NONE;             // 0-3 clouds, 45/48 fog
    switch (ww) {
        case 50: case 51: case 52: case 53: case 54: case 55:
        case 58: case 59:
            return DRIZZLE;                             // (59 drizzle and rain)
        case 56: case 57:
            return FREEZING_DRIZZLE;
        case 60: case 61: case 62: case 63:
            return RAIN;
        case 64: case 65:
            return HEAVY_RAIN;
        case 66: case 67:
            return FREEZING_RAIN;
        case 68: case 69:
            return RAIN_SNOW;
        case 70: case 71: case 72: case 73: case 74: case 75:
        case 76: case 77: case 78:                      // 77 snow grains
            return SNOW;
        case 79:
            return GRAUPEL;                             // ice pellets
        case 80: case 81:
            return RAIN;                                // rain showers
        case 82:
            return HEAVY_RAIN;                          // violent rain showers
        case 83: case 84:
            return RAIN_SNOW;
        case 85: case 86:
            return SNOW;
        case 87: case 88:
            return GRAUPEL;                             // snow pellets, small hail
        case 89: case 90:
            return HAIL;
        case 91: case 92:
            return RAIN;                                // rain, thunderstorm before
        case 93: case 94:
            return SNOW;
        case 95: case 97:
            return RAIN;                                // thunderstorm without hail
        case 96: case 99:
            return HAIL;                                // thunderstorm with hail
        case 98:
            return RAIN;
        default:
            return -1;
    }
}

QString PrecipType::abbreviation (int code)
{
    switch (code) {
        case NONE:             return "-";
        case DRIZZLE:          return "DZ";
        case RAIN:             return "RA";
        case HEAVY_RAIN:       return "+RA";
        case RAIN_SNOW:        return "RASN";
        case SNOW:             return "SN";
        case GRAUPEL:          return "GS";
        case HAIL:             return "GR";
        case FREEZING_RAIN:    return "FZRA";
        case FREEZING_DRIZZLE: return "FZDZ";
        default:               return "";
    }
}

QString PrecipType::name (int code)
{
    switch (code) {
        case NONE:             return tr("No precipitation");
        case DRIZZLE:          return tr("Drizzle");
        case RAIN:             return tr("Rain");
        case HEAVY_RAIN:       return tr("Heavy rain");
        case RAIN_SNOW:        return tr("Wet snow / rain and snow");
        case SNOW:             return tr("Snow");
        case GRAUPEL:          return tr("Graupel / ice pellets");
        case HAIL:             return tr("Hail");
        case FREEZING_RAIN:    return tr("Freezing rain");
        case FREEZING_DRIZZLE: return tr("Freezing drizzle");
        default:               return "";
    }
}

QRgb PrecipType::color (int code)
{
    // RADARXS radar-wms hclass_style
    switch (code) {
        case DRIZZLE:          return qRgb (191, 230, 160);
        case RAIN:             return qRgb ( 31, 143,  58);
        case HEAVY_RAIN:       return qRgb ( 15, 110,  46);
        case RAIN_SNOW:        return qRgb ( 39, 197, 214);
        case SNOW:             return qRgb ( 91, 141, 239);
        case GRAUPEL:          return qRgb (240, 160,  32);
        case HAIL:             return qRgb (224,  32,  42);
        case FREEZING_RAIN:    return qRgb (236,  72, 200);
        case FREEZING_DRIZZLE: return qRgb (247, 168, 222);
        default:               return qRgba (0, 0, 0, 0);    // none: transparent
    }
}
