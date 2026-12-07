/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#include <cassert>

#include "GribReader.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include "Util.h"
#include "DataQString.h"
#include "Therm.h"

//-------------------------------------------------------------------------------
GribReader::GribReader()
{
    ok = false;
	hasAltitude = false;
	ambiguousHeader = false;
	dewpointDataStatus = NO_DATA_IN_FILE;
	xmin =  1e300;
	xmax = -1e300;
	ymin =  1e300;
	ymax = -1e300;
}
//-------------------------------------------------------------------------------
void GribReader::openFile (const QString &fname, int nbrecs)
{
	continueDownload = true;
	setAllDataCenterModel.clear();
	setAllDates.clear ();
	setAllDataCode.clear ();
	
    if (!fname.isEmpty()) {
        openFilePriv (fname, nbrecs);
		createListDates ();
		ok = getNumberOfDates() > 0;
		if (ok) {
            computeAccumulationRecords ();
			analyseRecords ();
			computeMissingData ();   // RH DewPoint ThetaE
		}
    }
    else {
        clean_all_vectors();
    }
}
//-------------------------------------------------------------------------------
GribReader::~GribReader()
{
// 	DBGS("Destroy GribReader");
    clean_all_vectors();
}
//-------------------------------------------------------------------------------
void GribReader::clean_all_vectors ()
{
	for (auto const &it : mapGribRecords) {
		std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
		// clean_vector( *ls );
		delete ls;
	}
	mapGribRecords.clear();
}
//-------------------------------------------------------------------------------
void GribReader::clean_vector (std::vector<GribRecord *> &ls)
{
    for (auto & l : ls) {
        delete l;
        l = NULL;
    }
    ls.clear();
}
//---------------------------------------------------------------------------------
bool GribReader::storeRecordInMap (GribRecord *rec)
{
    if (rec==nullptr || !rec->isOk())
		return false;
	auto it = mapGribRecords.find(rec->getKey());
	if (it == mapGribRecords.end())
	{
		mapGribRecords[rec->getKey()] = new std::vector<std::shared_ptr<GribRecord>>;
		assert(mapGribRecords[rec->getKey()]);
	}

	mapGribRecords [rec->getKey()]->push_back (std::shared_ptr<GribRecord>(rec));

	if (xmin > rec->getXmin()) xmin = rec->getXmin();
	if (xmax < rec->getXmax()) xmax = rec->getXmax();
	if (ymin > rec->getYmin()) ymin = rec->getYmin();
	if (ymax < rec->getYmax()) ymax = rec->getYmax();

	if (rec->isOrientationAmbiguous()) {
		ambiguousHeader = true;
	}

	// Update list of records types
	setAllDataCode.insert (rec->getDataCode());
	setAllDataCenterModel.insert (rec->getDataCenterModel());

	if (rec->getLevelType()==LV_ISOBARIC
			&& (   rec->getLevelValue()==850
				|| rec->getLevelValue()==700
				|| rec->getLevelValue()==500
				|| rec->getLevelValue()==300
				|| rec->getLevelValue()==200
				)
	) {
		hasAltitude = true;
	}
	return true;
}

//---------------------------------------------------------------------------------
bool GribReader::checkAndStoreRecordInMap (GribRecord *rec)
{
    if (rec==nullptr || !rec->isOk())
		return false;
	  if (! (//-----------------------------------------
				(rec->getDataType()==GRB_PRESSURE_MSL
					&& rec->getLevelType()==LV_MSL && rec->getLevelValue()==0)
			//-----------------------------------------
			|| ( (rec->getDataType()==GRB_PRESSURE)
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| ( (rec->getDataType()==GRB_TMIN || rec->getDataType()==GRB_TMAX)
					&& rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
			//-----------------------------------------
			|| ( rec->getDataType()==GRB_DEWPOINT
					&& rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_TEMP
					&& rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
			|| (rec->getDataType()==GRB_TEMP
					&& rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_TEMP
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_TEMP
					&& rec->getLevelType()==LV_ISOBARIC
					&& (   rec->getLevelValue()==1000
						|| rec->getLevelValue()==975
						|| rec->getLevelValue()==950
						|| rec->getLevelValue()==925
						|| rec->getLevelValue()==900
						|| rec->getLevelValue()==875
						|| rec->getLevelValue()==850
						|| rec->getLevelValue()==825
						|| rec->getLevelValue()==800
						|| rec->getLevelValue()==775
						|| rec->getLevelValue()==750
						|| rec->getLevelValue()==725
						|| rec->getLevelValue()==700
						|| rec->getLevelValue()==650
						|| rec->getLevelValue()==600
						|| rec->getLevelValue()==550
						|| rec->getLevelValue()==500
						|| rec->getLevelValue()==400
						|| rec->getLevelValue()==300 
						|| rec->getLevelValue()==200 
						|| rec->getLevelValue()==100 ) )
			//-----------------------------------------
			// Current
			//-----------------------------------------
			|| ( (rec->getDataType()==GRB_CUR_VX || rec->getDataType()==GRB_CUR_VY
			      || rec->getDataType()==GRB_CUR_DIR || rec->getDataType()==GRB_CUR_SPEED)
                    /*&& rec->getLevelType()==LV_GND_SURF
                    && rec->getLevelValue()==0*/ )
			//-----------------------------------------
			// Wind
			//-----------------------------------------
			|| ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
			    || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
					&& rec->getLevelType()==LV_ABOV_GND
					&& (   rec->getLevelValue()==1
						|| rec->getLevelValue()==2
						|| rec->getLevelValue()==3
						|| rec->getLevelValue()==10 ) )
			|| ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
			    || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
					&& rec->getLevelType()==LV_MSL
					&& rec->getLevelValue()==0 )
			|| ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
			    || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
					&& rec->getLevelType()==LV_GND_SURF)
			|| ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
			    || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
					&& rec->getLevelType()==LV_ISOBARIC
					&& (   rec->getLevelValue()==925
						|| rec->getLevelValue()==1000
						|| rec->getLevelValue()==800
						|| rec->getLevelValue()==600
						|| rec->getLevelValue()==400
						|| rec->getLevelValue()==100
						|| rec->getLevelValue()==850
						|| rec->getLevelValue()==700
						|| rec->getLevelValue()==500
						|| rec->getLevelValue()==300
						|| rec->getLevelValue()==200 ) )
			//-----------------------------------------
			//-----------------------------------------
			|| (rec->getDataType()==GRB_HUMID_SPEC
					&& rec->getLevelType()==LV_ISOBARIC
					&& (   rec->getLevelValue()==925
						|| rec->getLevelValue()==850
						|| rec->getLevelValue()==700
						|| rec->getLevelValue()==600
						|| rec->getLevelValue()==500
						|| rec->getLevelValue()==400
						|| rec->getLevelValue()==300
						|| rec->getLevelValue()==200 ) )
			//-----------------------------------------
			|| (rec->getDataType()==GRB_HUMID_SPEC
					&& rec->getLevelType()==LV_ABOV_GND
					&& (   rec->getLevelValue()==2 ) )
			//-----------------------------------------
			|| (rec->getDataType()==GRB_GEOPOT_HGT
					&& rec->getLevelType()==LV_ISOTHERM0 && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_GEOPOT_HGT
					&& rec->getLevelType()==LV_ISOBARIC
					&& (   rec->getLevelValue()==925
						|| rec->getLevelValue()==850
						|| rec->getLevelValue()==700
						|| rec->getLevelValue()==600
						|| rec->getLevelValue()==500
						|| rec->getLevelValue()==400
						|| rec->getLevelValue()==300
						|| rec->getLevelValue()==200 ) )
			//-----------------------------------------
			|| (rec->getDataType()==GRB_PRECIP_TOT
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_PRECIP_RATE
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_SNOW_DEPTH
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_SNOW_CATEG
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_FRZRAIN_CATEG
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			// ECMWF inputs of snow depth and of the snow / freezing rain
			// categories, see computeMissingData
			|| ((rec->getDataType()==GRB_PRV_SNOW_WEQ || rec->getDataType()==GRB_PRV_SNOW_DENS
			     || rec->getDataType()==GRB_PRV_PTYPE)
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_CLOUD_TOT
					&& rec->getLevelType()==LV_ATMOS_ALL && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_CLOUD_TOT
					&& rec->getLevelType()==LV_CLOUD_LOW_LAYER && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_CLOUD_TOT
					&& rec->getLevelType()==LV_CLOUD_MID_LAYER && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_CLOUD_TOT
					&& rec->getLevelType()==LV_CLOUD_HIG_LAYER && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_LOW_TOP && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_MID_TOP && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_HIG_TOP && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_LOW_BOTTOM && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_MID_BOTTOM && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_PRESSURE
					&& rec->getLevelType()==LV_CLOUD_HIG_BOTTOM && rec->getLevelValue()==0)
			//-----------------------------------------
			|| (rec->getDataType()==GRB_HUMID_REL
					&& rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
			|| (rec->getDataType()==GRB_HUMID_REL
					&& rec->getLevelType()==LV_ISOBARIC
					&& (   rec->getLevelValue()==1000
						|| rec->getLevelValue()==975
						|| rec->getLevelValue()==950
						|| rec->getLevelValue()==925
						|| rec->getLevelValue()==900
						|| rec->getLevelValue()==875
						|| rec->getLevelValue()==850
						|| rec->getLevelValue()==825
						|| rec->getLevelValue()==800
						|| rec->getLevelValue()==775
						|| rec->getLevelValue()==750
						|| rec->getLevelValue()==725
						|| rec->getLevelValue()==700
						|| rec->getLevelValue()==650
						|| rec->getLevelValue()==600
						|| rec->getLevelValue()==550
						|| rec->getLevelValue()==500
						|| rec->getLevelValue()==400
						|| rec->getLevelValue()==300 
						|| rec->getLevelValue()==200 
						|| rec->getLevelValue()==100 ) )
			//-----------------------------------------
			|| (rec->getDataType()==GRB_TEMP_POT
					&& rec->getLevelType()==LV_SIGMA && rec->getLevelValue()==9950)
			//-----------------------------------------
            || (rec->getDataType()==GRB_CAPE
                            && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_CAPE
                            && rec->getLevelValue()==LV_PRIVATE && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_CIN
					&& rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
			|| (rec->getDataType()==GRB_WIND_GUST
				&& (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
					|| (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
				))
            || (rec->getDataType()==GRB_WIND_GUST_VX
                && (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
                    || (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
                ))
            || (rec->getDataType()==GRB_WIND_GUST_VY
                && (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
                    || (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
                ))
			//-----------------------------------------
            || (rec->getDataType()==GRB_WTMP
                            && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_COMP_REFL
                    && rec->getLevelType()==LV_ATMOS_ALL)
            //-----------------------------------------
			|| (rec->getLevelType()==LV_GND_SURF
				&& (   rec->getDataType()==GRB_WAV_SIG_HT
					|| rec->getDataType()==GRB_WAV_DIR
					|| rec->getDataType()==GRB_WAV_PER
					|| rec->getDataType()==GRB_WAV_WND_DIR
					|| rec->getDataType()==GRB_WAV_WND_HT
					|| rec->getDataType()==GRB_WAV_WND_PER
					|| rec->getDataType()==GRB_WAV_SWL_DIR
					|| rec->getDataType()==GRB_WAV_SWL_HT
					|| rec->getDataType()==GRB_WAV_SWL_PER
					|| rec->getDataType()==GRB_WAV_PRIM_DIR
					|| rec->getDataType()==GRB_WAV_PRIM_PER
					|| rec->getDataType()==GRB_WAV_SCDY_DIR
					|| rec->getDataType()==GRB_WAV_SCDY_PER
					|| rec->getDataType()==GRB_WAV_WHITCAP_PROB
					|| rec->getDataType()==GRB_WAV_MAX_PER
					|| rec->getDataType()==GRB_WAV_MAX_DIR
					|| rec->getDataType()==GRB_WAV_MAX_HT
				))
			)
		)
	{
		return false;
	}
	storeRecordInMap (rec);
	return true;
}

//---------------------------------------------------------------------------------
int GribReader::seekgb_zu (
	ZUFILE *lugb, g2int iseek, g2int mseek,g2int *lskip,g2int *lgrib)
{
	g2int ipos,nread,lim;
	uint32_t end;
	unsigned char *cbuf = (unsigned char *) malloc (mseek);
	unsigned char version = 0;
	*lgrib = 0;
	nread=mseek;
	ipos=iseek;
	while (*lgrib==0 && nread==mseek) {
		zu_seek (lugb, ipos, SEEK_SET);
		nread = zu_read (lugb, cbuf, mseek);
		lim = nread-8;
		//Util::dumpchars(cbuf,0,16);
		for (g2int k=0; k<lim; k++) {
			// search GRIB...2
			if (cbuf[k]=='G' && cbuf[k+1]=='R' && cbuf[k+2]=='I' && cbuf[k+3]=='B'
				&& (cbuf[k+7] == 1 || cbuf[k+7] == 2)    // requested version
			) {
				g2int k4, lengrib;

				version = cbuf[k+7];
				//  LOOK FOR '7777' AT END OF GRIB MESSAGE
				if (version == 1) {
					lengrib = (g2int)(cbuf[k+4]<<16)+(cbuf[k+5]<<8)+cbuf[k+6];
				}
				else {
					lengrib = (g2int)(cbuf[k+12]<<24)+(cbuf[k+13]<<16)+(cbuf[k+14]<<8)+(cbuf[k+15]);
				}
				zu_seek (lugb, ipos+k+lengrib-4, SEEK_SET);
				k4 = zu_read (lugb, &end, 4);
				if (k4 == 4 && end == 926365495) {      // "7777" found
					//DBG("FOUND GRIB2 FIELD lengrib=%ld", lengrib);
					*lskip=ipos+k;
					*lgrib=lengrib;
					break;
				}
			}
        }
        ipos=ipos+lim;
	}
	free(cbuf);
	return version;
}

//---------------------------------------------------------------------------------
bool GribReader::readGribRecord(int id)
{
    //--------------------------------------------------------
    // Lecture de l'ensemble des GribRecord du fichier
    // et stockage dans les listes appropriées.
    //--------------------------------------------------------
    GribRecord *rec;
	bool eof;

    rec = new GribRecord(file, id);

    if (!rec->isOk()) {
    	delete rec;
    	return true;
	}

	eof = rec->isEof();

	if (rec->isDataKnown())
    {
//            DBG("%d %d %d %d", rec->getDataType(),rec->getLevelType(), rec->getLevelValue(), rec->getRecordCurrentDate());
		if (checkAndStoreRecordInMap (rec)) {
			rec = nullptr; // release ownership
			ok = true;   // at least 1 record ok
		}
		else {
			fprintf(stderr,
				"GribReader: id=%d unknown data: key=0x%lx  idCenter==%d && idModel==%d && idGrid==%d dataType==%d\n",
				rec->getId(),
				rec->getKey(),
				rec->getIdCenter(), rec->getIdModel(), rec->getIdGrid(),
				rec->getDataType()
			);
		}
	}
	delete rec;
	return eof;
}
//---------------------------------------------------------------------------------
bool GribReader::readGrib2Record(int id, g2int lgrib)
{
	bool eof = false;
    unsigned char *cgrib;
    g2int  listsec0[3],listsec1[13],numlocal,numfields;
    int    unpack=1, ierr=0;
    gribfield  *gfld;
    g2int expand=1;
	int idrec=0;

	cgrib = (unsigned char *) malloc (lgrib);
    if (cgrib == nullptr)
		return true;

	if (zu_read(file, cgrib, lgrib) == lgrib)
	{
		numfields = 0;
		numlocal = 0;
		ierr = g2_info (cgrib,listsec0,listsec1,&numfields,&numlocal);
		if (ierr == 0) {
			// analyse values returned by g2_info
            // added by david to handle discipling
            int discipline = listsec0[0];

			int idCenter = listsec1[0];
			int refyear  = listsec1[5];
			int refmonth = listsec1[6];
			int refday   = listsec1[7];
			int refhour  = listsec1[8];
			int refminute= listsec1[9];
			int refsecond= listsec1[10];
			time_t refDate = DataRecordAbstract::UTC_mktime
								(refyear,refmonth,refday,refhour,refminute,refsecond);
			// 				idModel
			// 				idGrid
			// extract fields
			for (g2int n=0; n<numfields; n++) {
                gfld = nullptr;
				ierr = g2_getfld (cgrib, n+1, unpack, expand, &gfld);
				if (ierr == 0) {
					idrec++;
                    //DBG("LOAD FIELD idrec=%d/%d field=%ld/%ld numlocal=%ld",idrec,nbrecs, n+1,numfields, numlocal);
                    Grib2Record *rec = new Grib2Record (gfld, idrec, idCenter, refDate, discipline);
					if (rec->isOk() && checkAndStoreRecordInMap(rec)) {
                        //DBG("storeRecordInMap %d", rec->getId());
						rec = nullptr; // release ownership
						ok = true;   // at least 1 record ok
					}
					else {
						delete rec;
#if 0						
						Grib2RecordMarker mark = rec->getGrib2RecordMarker();
						if (!allUnknownRecords.contains(mark)) {
							allUnknownRecords << mark;
							mark.dbgRec();
						}
#endif
					}
				}
				if (gfld)
					g2_free(gfld);
			}
		}
	}
	free(cgrib);
	return eof;
}
//---------------------------------------------------------------------------------
void GribReader::readGribFileContent (int nbrecs)
{
    int id = 0;
	bool end;
    g2int lskip=0,lgrib=0,iseek=0;

	ok = false;
    fileSize = zu_filesize(file);
    if (file->type == ZU_COMPRESS_BZIP) {
    	do{
			if (id%4 == 1)
				emit valueChanged ((int)(100.0*id/nbrecs));
			id ++;
			end = readGribRecord(id);
		} while (continueDownload && !end);
    }
    else do {
		int version = seekgb_zu (file, iseek, 64*1024, &lskip, &lgrib);
		if (id%4 == 1)
			emit valueChanged ((int)(100.0*id/nbrecs));

		if (lgrib == 0)
			break;    // end loop at EOF or problem
		iseek = lskip + lgrib;
		if (zu_seek (file, lskip, SEEK_SET) )
			break;

		id ++;
		if (version == 1) {
			end = readGribRecord(id);
		}
		else {
			end = readGrib2Record(id, lgrib);
		}
    } while (continueDownload && !end);

	if (! continueDownload)
		ok = false;
}

//---------------------------------------------------------------------------------
void  GribReader::computeAccumulationRecords (DataCode dtc)
{
    std::set<time_t>  setdates = getListDates();
    GribRecord *prev = nullptr;
    int p1 = 0, p2 = 0;

    if (setdates.empty())
        return;

	// XXX only work if P2 -P1 === delta time
    std::set<time_t>::reverse_iterator rit;
	for (rit = setdates.rbegin(); rit != setdates.rend(); ++rit)
    {
		time_t date = *rit;
		GribRecord *rec = getRecord( dtc, date );
		if ( !rec )
			continue;

		if (prev != nullptr ) {
#if 0
			printf("rec %d, prev %d %d timerange %d per sec %d\n", rec->getPeriodP1(), prev->getPeriodP1(), prev->getPeriodP2(), prev->getTimeRange(),
			 prev->getResoSec());
#endif
			if (prev->getPeriodP1() == rec->getPeriodP1()) {
				if (rec->getTimeRange() == 4) {
					// accumulation 
					// prev = prev -rec
					prev->substract(*rec);
					p1 = rec->getPeriodP2();
				}
				else if (rec->getTimeRange() == 3) {
					// average
					// prev = (prev*d2 - rec*d1) / (double) (d2 - d1);
					prev->average(*rec);
					p1 = rec->getPeriodP2();
				}
			}
			if (p2 > p1 && rec->getTimeRange() == 4) {
				//p1 and p2 units is getPeriodSec second convert to hour
				prev->multiplyAllData( 3600.0/((p2 -p1)* prev->getResoSec()) );
			}
		}
		prev = rec;
        p1 = prev->getPeriodP1();
		p2 = prev->getPeriodP2();
	}
	if (prev != nullptr && p2 > p1 && prev->getTimeRange() == 4 ) {
	    // the last one
        prev->multiplyAllData( 3600.0/((p2 -p1) * prev->getResoSec()));
	}
}

//---------------------------------------------------------------------------------
void  GribReader::computeAccumulationRecords ()
{
	computeAccumulationRecords (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
	computeAccumulationRecords (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
	computeAccumulationRecords (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
}

//---------------------------------------------------------------------------------
void  GribReader::copyFirstCumulativeRecord ()
{
	copyFirstCumulativeRecord (DataCode(GRB_TMIN, LV_ABOV_GND, 2));
	copyFirstCumulativeRecord (DataCode(GRB_TMAX, LV_ABOV_GND, 2));
    copyFirstCumulativeRecord (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
	copyFirstCumulativeRecord (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
	copyFirstCumulativeRecord (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
	copyFirstCumulativeRecord (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
	copyFirstCumulativeRecord (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeFirstCumulativeRecord ()
{
	removeFirstCumulativeRecord (DataCode(GRB_TMIN, LV_ABOV_GND, 2));
	removeFirstCumulativeRecord (DataCode(GRB_TMAX, LV_ABOV_GND, 2));
    removeFirstCumulativeRecord (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
	removeFirstCumulativeRecord (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
	removeFirstCumulativeRecord (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
	removeFirstCumulativeRecord (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
	removeFirstCumulativeRecord (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeFirstCumulativeRecord (DataCode dtc)
{
	time_t dateref = getRefDateForData (dtc);
	GribRecord *rec = getFirstGribRecord (dtc);

	if (rec!= nullptr && rec->getRecordCurrentDate() == dateref)
	{
		auto liste = getListOfGribRecords (dtc);
		if (liste != nullptr) {
			std::vector<std::shared_ptr<GribRecord>>::iterator it;
			for (it=liste->begin(); it!=liste->end() && (*it).get() !=rec; ++it)
			{
			}
			assert(it!=liste->end());
			if ((*it).get() == rec) {
				liste->erase(it);
			}
		}
	}
}
//---------------------------------------------------------------------------------
void  GribReader::copyFirstCumulativeRecord (DataCode dtc)
{
	time_t dateref = getRefDateForData (dtc);
	GribRecord *rec = getRecord (dtc, dateref);
	if (rec == nullptr && dateref != 0)
	{
		rec = getFirstGribRecord (dtc);
		if (rec != nullptr)
		{
			GribRecord *r2 = new GribRecord (*rec, false);
			r2->setRecordCurrentDate (dateref);    // 1er enregistrement factice
			storeRecordInMap (r2);
		}
	}
}
//---------------------------------------------------------------------------------
void  GribReader::copyMissingWaveRecords (DataCode dtc)
{
	std::set<time_t>  setdates = getListDates();
	std::set<time_t>::iterator itd, itd2;
	for (itd=setdates.begin(); itd!=setdates.end(); ++itd) {
		time_t date = *itd;
		GribRecord *rec = getRecord (dtc, date);
		if (rec != nullptr)
			continue;
		itd2 = itd;
		do {
			++itd2;	// next date
			if (itd2 == setdates.end())
				break;
			time_t date2 = *itd2;
			GribRecord *rec2 = getRecord (dtc, date2);
			if (rec2) {
				if (!rec2->isDuplicated()) {
					// create a copied record from date2
					GribRecord *r2 = new GribRecord (*rec2, false);
					r2->setRecordCurrentDate (date);
					storeRecordInMap (r2);
				}
				break;
			}
		} while (1);
	}
}
//---------------------------------------------------------------------------------
void  GribReader::interpolateMissingRecords (DataCode dtc)
{
	std::set<time_t>  setdates = getListDates();
	std::set<time_t>::iterator itd, itd2;
	for (itd=setdates.begin(); itd!=setdates.end(); ++itd) {
		time_t date = *itd;
		GribRecord *rec = getRecord (dtc, date);
		if (rec != nullptr)
			continue;
		itd2 = itd;
		do {
			++itd2;	// next date
			if (itd2 == setdates.end())
				break;
			time_t date2 = *itd2;
			GribRecord *rec2 = getRecord (dtc, date2);
			if (rec2) {
				if (!rec2->isInterpolated()) {
					// create a copied record from date2
					GribRecord *r2 = new GribRecord (*rec2, false);
					r2->setRecordCurrentDate (date);
					r2->setInterpolated(true);
					storeRecordInMap (r2);
				}
				break;
			}
		} while (1);
	}
}
//---------------------------------------------------------------------------------
void  GribReader::copyMissingWaveRecords ()
{
	copyMissingWaveRecords (DataCode(GRB_WAV_SIG_HT,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_WND_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_WND_HT,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_WND_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_SWL_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_SWL_HT,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_SWL_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_PRIM_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_PRIM_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_SCDY_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_SCDY_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_WHITCAP_PROB,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_MAX_DIR,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_MAX_PER,LV_GND_SURF,0));
	copyMissingWaveRecords (DataCode(GRB_WAV_MAX_HT,LV_GND_SURF,0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeMissingWaveRecords ()
{
	std::vector<std::shared_ptr<GribRecord>>::iterator itv;
	for (auto const & it: mapGribRecords) {
		auto ls = it.second;
		for (itv=ls->begin(); itv!=ls->end();  ) {
			GribRecord *rec = (*itv).get();
			if (rec && rec->isOk()
				  && rec->isWaveData() && rec->isDuplicated()) 
			{
				itv = ls->erase (itv);
			}
			else {
				++itv;
			}
		}
	}
}
//---------------------------------------------------------------------------------
void GribReader::interpolateMissingRecords ()
{
	interpolateMissingRecords (DataCode(GRB_WIND_GUST,LV_GND_SURF,0));
	interpolateMissingRecords (DataCode(GRB_WIND_GUST,LV_ABOV_GND,10));
	interpolateMissingRecords (DataCode(GRB_TEMP,LV_ABOV_GND,2));
	interpolateMissingRecords (DataCode(GRB_HUMID_REL, LV_ABOV_GND, 2));
	interpolateMissingRecords (DataCode(GRB_DEWPOINT, LV_ABOV_GND, 2));

	interpolateMissingRecords (DataCode(GRB_TMIN, LV_ABOV_GND, 2));
	interpolateMissingRecords (DataCode(GRB_TMAX, LV_ABOV_GND, 2));

    interpolateMissingRecords (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
	interpolateMissingRecords (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
	interpolateMissingRecords (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
	interpolateMissingRecords (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
	interpolateMissingRecords (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));

	interpolateMissingRecords (DataCode(GRB_WIND_VX,LV_ABOV_GND,10));
	interpolateMissingRecords (DataCode(GRB_WIND_VY,LV_ABOV_GND,10));

	interpolateMissingRecords (DataCode(GRB_WIND_SPEED,LV_ABOV_GND,10));
	interpolateMissingRecords (DataCode(GRB_WIND_DIR,LV_ABOV_GND,10));

	interpolateMissingRecords (DataCode(GRB_WIND_VX,LV_GND_SURF,0));
	interpolateMissingRecords (DataCode(GRB_WIND_VY,LV_GND_SURF,0));

	interpolateMissingRecords (DataCode(GRB_CUR_VX,LV_GND_SURF,0));
	interpolateMissingRecords (DataCode(GRB_CUR_VY,LV_GND_SURF,0));

	interpolateMissingRecords (DataCode(GRB_CUR_DIR,LV_GND_SURF,0));
	interpolateMissingRecords (DataCode(GRB_CUR_SPEED,LV_GND_SURF,0));
}

//---------------------------------------------------------------------------------
void GribReader::removeInterpolateRecords ()
{
	std::vector<std::shared_ptr<GribRecord>>::iterator itv;
	for (auto const & it: mapGribRecords) {
		std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
		
		for (itv=ls->begin(); itv!=ls->end();  ) {
			GribRecord *rec = (*itv).get();
			if (rec && rec->isOk()
				  && ! rec->isWaveData() && rec->isInterpolated()) 
			{
				itv = ls->erase (itv);
			}
			else {
				++itv;
			}
		}
	}
}
//----------------------------------------------------------------------------
void GribReader::computeMissingData ()
{
	//-----------------------------------------------------
	// Convert specific humidity to relative humidity
	//-----------------------------------------------------
	if (   getNumberOfGribRecords (DataCode(GRB_HUMID_REL, LV_ABOV_GND, 2)) == 0
	    && getNumberOfGribRecords (DataCode(GRB_HUMID_SPEC, LV_ABOV_GND, 2)) > 0)
	{
		
		for (long date : setAllDates)
		{
            GribRecord *recModel = getRecord (DataCode(GRB_HUMID_SPEC,LV_ABOV_GND,2),date);
			if (recModel != nullptr)
			{
				GribRecord *recHumidRel = new GribRecord(*recModel);

                recHumidRel->setDataType (GRB_HUMID_REL);
                for (int i=0; i<recModel->getNi(); i++)
                {
                    for (int j=0; j<recModel->getNj(); j++)
                    {
                        double x, y;
                        recModel->getXY(i,j, &x, &y);
                        double dp = computeHumidRel (x, y, date);
                        recHumidRel->setValue(i, j, dp);
                    }
                }
                storeRecordInMap (recHumidRel);
            }
		}
	}
	
	//-----------------------------------------------------
	// Relative humidity from temperature and dew point at 2 m
	// (ECMWF open data has no 2 m humidity), inverse of dewpointHardy
	//-----------------------------------------------------
	if (   getNumberOfGribRecords (DataCode(GRB_HUMID_REL, LV_ABOV_GND, 2)) == 0
	    && getNumberOfGribRecords (DataCode(GRB_DEWPOINT, LV_ABOV_GND, 2)) > 0
	    && getNumberOfGribRecords (DataCode(GRB_TEMP, LV_ABOV_GND, 2)) > 0)
	{
		for (long date : setAllDates)
		{
			GribRecord *recTemp = getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2), date);
			GribRecord *recDew  = getRecord (DataCode(GRB_DEWPOINT,LV_ABOV_GND,2), date);
			if (recTemp == nullptr || recDew == nullptr
			        || recTemp->getNi() != recDew->getNi() || recTemp->getNj() != recDew->getNj())
				continue;
			GribRecord *recHumidRel = new GribRecord(*recTemp);
			recHumidRel->setDataType (GRB_HUMID_REL);
			for (int i=0; i<recTemp->getNi(); i++)
			{
				for (int j=0; j<recTemp->getNj(); j++)
				{
					double t  = recTemp->getValue (i, j);
					double td = recDew->getValue (i, j);
					double rh = GRIB_NOTDEF;
					if (GribDataIsDef(t) && GribDataIsDef(td)) {
						t  -= 273.15;
						td -= 273.15;
						rh = 100.0 * exp (17.62*td/(243.12+td) - 17.62*t/(243.12+t));
						if (rh > 100.0) rh = 100.0;
					}
					recHumidRel->setValue (i, j, rh);
				}
			}
			storeRecordInMap (recHumidRel);
		}
	}

	//-----------------------------------------------------
	// ECMWF open data: snow depth from its water equivalent and density,
	// snow and freezing rain categories from the precipitation type, and
	// the 0 deg C isotherm from the temperature profile
	//-----------------------------------------------------
	computeEcmwfSnowAndPrecipType ();
	computeIsotherm0FromProfile ();

	//-----------------------------------------------------
	// Are dewpoint data in file ?
	// If no, compute it with Magnus-Tetens formula, if possible.
	//-----------------------------------------------------
	dewpointDataStatus = DATA_IN_FILE;
	if (getNumberOfGribRecords (DataCode(GRB_DEWPOINT, LV_ABOV_GND, 2)) == 0)
	{
		dewpointDataStatus = NO_DATA_IN_FILE;
		if (  getNumberOfGribRecords (DataCode(GRB_HUMID_REL, LV_ABOV_GND, 2)) > 0
		   && getNumberOfGribRecords (DataCode(GRB_TEMP, LV_ABOV_GND, 2)) > 0)
		{
			dewpointDataStatus = COMPUTED_DATA;
			for (auto date : setAllDates)
			{
                GribRecord *recTemp = getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2),date);
                GribRecord *recHumid = getRecord (DataCode(GRB_HUMID_REL,LV_ABOV_GND,2), date);
                if (recTemp != nullptr && recHumid != nullptr)
				{
					// Crée un GribRecord avec les dewpoints calculés
					GribRecord *recModel = recTemp;
					GribRecord *recDewpoint = new GribRecord(*recModel);
                    recDewpoint->setDataType (GRB_DEWPOINT);
                    for (int i=0; i<recModel->getNi(); i++)
                    {
                        for (int j=0; j<recModel->getNj(); j++)
                        {
                            double lon, lat;

                            recModel->getXY(i,j, &lon, &lat);
                            double temp = recTemp->getInterpolatedValue   (lon, lat);
                            double humid = recHumid->getInterpolatedValue (lon, lat);
                            double dp = DataRecordAbstract::dewpointHardy (temp, humid);
                            recDewpoint->setValue(i, j, dp);
                        }
                    }
                    storeRecordInMap (recDewpoint);
                }
			}
		}
	}
	//-----------------------------------------------------
	// Precompute theta-e records in altitude
	//-----------------------------------------------------
	if (hasAltitude)
	{
		double thmin = 10000;
		double thmax = -10000;
		std::set<Altitude> allAlts = getAllAltitudes (GRB_HUMID_REL);
		for (auto altitude : allAlts)
		{	// all altitudes
				//DBGQS(AltitudeStr::toString(altitude));
			for (long date : setAllDates)
			{	// all dates
					//GribRecord *recHumidSpec = getRecord (DataCode(GRB_HUMID_SPEC,altitude.levelType, altitude.levelValue),date);
				GribRecord *recHumidRel = getRecord (DataCode(GRB_HUMID_REL,altitude.levelType, altitude.levelValue),date);
				GribRecord *recTemp = getRecord (DataCode(GRB_TEMP,altitude.levelType, altitude.levelValue),date);
				// if (recHumidSpec && recTemp)
				if (recHumidRel && recTemp)
				{  // Crée un GribRecord avec les theta-e calculées
					GribRecord *recThetaE = new GribRecord (*recTemp);
                    recThetaE->setDuplicated (false);
                    recThetaE->setDataType (GRB_PRV_THETA_E);
                    double P = -1;
                    if (altitude.levelType == LV_ISOBARIC)
                        P = altitude.levelValue;
                    else if (altitude.levelType == LV_ABOV_GND)
                        P = Therm::m2hpa (altitude.levelValue);
                    if (P > 0) {
                        for (int i=0; i<recThetaE->getNi(); i++)
                        {
                            for (int j=0; j<recThetaE->getNj(); j++)
                            {
                                double T = recTemp->getValue (i, j);
                                double RH = recHumidRel->getValue (i, j);
                                double thetae = Therm::thetaEfromHR (T,P,RH);
                                recThetaE->setValue (i, j, thetae);
                                if (thetae > thmax) thmax=thetae;
                                if (thetae < thmin) thmin=thetae;
                            }
                        }
                        storeRecordInMap (recThetaE);
                    }
                }
			}
		}
		//DBG("%g %g", thmin-273.15,thmax-273.15);
	}
}
//-------------------------------------------------------
//----------------------------------------------------------------------------
// A copy of model (same grid and date) as dtc, with every value set to NOTDEF
static GribRecord *newRecordLike (GribRecord *model, const DataCode &dtc)
{
	GribRecord *rec = new GribRecord(*model);
	rec->setDataCode (dtc);
	for (int i=0; i<model->getNi(); i++)
		for (int j=0; j<model->getNj(); j++)
			rec->setValue (i, j, GRIB_NOTDEF);
	return rec;
}
static bool sameGrid (const GribRecord *a, const GribRecord *b)
{
	return a && b && a->getNi() == b->getNi() && a->getNj() == b->getNj();
}
//----------------------------------------------------------------------------
void GribReader::computeEcmwfSnowAndPrecipType ()
{
	const DataCode SFC_WEQ (GRB_PRV_SNOW_WEQ, LV_GND_SURF, 0);
	const DataCode SFC_DENS (GRB_PRV_SNOW_DENS, LV_GND_SURF, 0);
	const DataCode SFC_PTYPE (GRB_PRV_PTYPE, LV_GND_SURF, 0);
	const DataCode SNOW_DEPTH (GRB_SNOW_DEPTH, LV_GND_SURF, 0);
	const DataCode SNOW_CATEG (GRB_SNOW_CATEG, LV_GND_SURF, 0);
	const DataCode FRZRAIN_CATEG (GRB_FRZRAIN_CATEG, LV_GND_SURF, 0);

	// Snow depth (m) = water equivalent (m) x 1000 / density (kg/m3)
	if (getNumberOfGribRecords (SNOW_DEPTH) == 0
	        && getNumberOfGribRecords (SFC_WEQ) > 0 && getNumberOfGribRecords (SFC_DENS) > 0)
	{
		for (long date : setAllDates)
		{
			GribRecord *weq = getRecord (SFC_WEQ, date);
			GribRecord *dens = getRecord (SFC_DENS, date);
			if (!sameGrid (weq, dens))
				continue;
			GribRecord *rec = newRecordLike (weq, SNOW_DEPTH);
			for (int i=0; i<weq->getNi(); i++)
				for (int j=0; j<weq->getNj(); j++) {
					double w = weq->getValue (i, j);
					double d = dens->getValue (i, j);
					if (!GribDataIsDef(w))
						continue;
					if (w <= 0)
						rec->setValue (i, j, 0);
					else if (GribDataIsDef(d) && d > 0)
						rec->setValue (i, j, w * 1000.0 / d);
				}
			storeRecordInMap (rec);
		}
	}

	// Precipitation type (WMO code table 4.201): 1 rain, 3 freezing rain,
	// 5 snow, 6 wet snow, 7 mixture of rain and snow, 8 ice pellets,
	// 12 freezing drizzle. Snow category: 5, 6, 7; freezing rain: 3, 12.
	if (getNumberOfGribRecords (SFC_PTYPE) > 0)
	{
		bool doSnow = getNumberOfGribRecords (SNOW_CATEG) == 0;
		bool doFrz = getNumberOfGribRecords (FRZRAIN_CATEG) == 0;
		for (long date : setAllDates)
		{
			GribRecord *pt = getRecord (SFC_PTYPE, date);
			if (pt == nullptr)
				continue;
			GribRecord *snow = doSnow ? newRecordLike (pt, SNOW_CATEG) : nullptr;
			GribRecord *frz = doFrz ? newRecordLike (pt, FRZRAIN_CATEG) : nullptr;
			for (int i=0; i<pt->getNi(); i++)
				for (int j=0; j<pt->getNj(); j++) {
					double v = pt->getValue (i, j);
					if (!GribDataIsDef(v))
						continue;
					int code = (int) lround (v);
					if (snow) snow->setValue (i, j, (code == 5 || code == 6 || code == 7) ? 1 : 0);
					if (frz) frz->setValue (i, j, (code == 3 || code == 12) ? 1 : 0);
				}
			if (snow) storeRecordInMap (snow);
			if (frz) storeRecordInMap (frz);
		}
	}
}
//----------------------------------------------------------------------------
// Height (m above sea level) of the 0 deg C isotherm, for ECMWF open data,
// which has no such field, defined as ICON's HZEROCL so that the two models
// look alike in XyGrib:
// - the highest 0 deg C crossing of the column made of the 2 m air at the
//   model ground and the pressure levels above it (a warm layer above cold
//   ground included); the ground height is the geopotential height profile
//   at the surface pressure (linear in ln p)
// - where the column is below 0 deg C down to the ground: the model ground
//   height. That is what HZEROCL holds there: against ICON files of the same
//   days it is within a few tens of metres of the IFS ground height in such
//   columns (and ECMWF's own deg0l is 0 m above the ground there).
// Missing only where the column is above 0 deg C up to the top level.
void GribReader::computeIsotherm0FromProfile ()
{
	const DataCode ISO0 (GRB_GEOPOT_HGT, LV_ISOTHERM0, 0);
	const DataCode T2 (GRB_TEMP, LV_ABOV_GND, 2);
	const DataCode PS (GRB_PRESSURE, LV_GND_SURF, 0);
	if (getNumberOfGribRecords (ISO0) > 0
	        || getNumberOfGribRecords (T2) == 0 || getNumberOfGribRecords (PS) == 0)
		return;
	GribRecord *first = getFirstGribRecord (T2);
	if (first == nullptr || first->getDataCenterModel() != ECMWF)
		return;

	// levels with temperature and geopotential height, bottom up
	std::vector<int> levels;
	for (const Altitude &alt : getAllAltitudes (GRB_TEMP)) {
		if (alt.levelType != LV_ISOBARIC)
			continue;
		if (getNumberOfGribRecords (DataCode(GRB_GEOPOT_HGT, LV_ISOBARIC, alt.levelValue)) > 0)
			levels.push_back (alt.levelValue);
	}
	if (levels.size() < 3)
		return;
	std::sort (levels.begin(), levels.end(), std::greater<int>());
	const int n = levels.size();

	for (long date : setAllDates)
	{
		GribRecord *t2 = getRecord (T2, date);
		GribRecord *ps = getRecord (PS, date);
		if (!sameGrid (t2, ps))
			continue;
		std::vector<GribRecord *> recT (n), recZ (n);
		bool ok = true;
		for (int k=0; k<n && ok; k++) {
			recT[k] = getRecord (DataCode(GRB_TEMP, LV_ISOBARIC, levels[k]), date);
			recZ[k] = getRecord (DataCode(GRB_GEOPOT_HGT, LV_ISOBARIC, levels[k]), date);
			ok = sameGrid (t2, recT[k]) && sameGrid (t2, recZ[k]);
		}
		if (!ok)
			continue;
		GribRecord *rec = newRecordLike (t2, ISO0);
		std::vector<double> lnp (n), z (n), t (n);
		for (int k=0; k<n; k++)
			lnp[k] = log ((double) levels[k]);
		for (int i=0; i<t2->getNi(); i++)
			for (int j=0; j<t2->getNj(); j++)
			{
				double tg = t2->getValue (i, j);
				double p = ps->getValue (i, j);
				bool def = GribDataIsDef(tg) && GribDataIsDef(p) && p > 0;
				for (int k=0; k<n && def; k++) {
					z[k] = recZ[k]->getValue (i, j);
					t[k] = recT[k]->getValue (i, j);
					def = GribDataIsDef(z[k]) && GribDataIsDef(t[k]);
				}
				if (!def)
					continue;
				// model ground height: z at the surface pressure, linear in
				// ln p between the levels around it (extrapolated below the
				// lowest one)
				double lsp = log (p / 100.0);
				int k0 = 0;
				while (k0 < n-2 && lsp < lnp[k0+1])
					k0++;
				double zs = z[k0] + (lsp - lnp[k0]) / (lnp[k0+1] - lnp[k0]) * (z[k0+1] - z[k0]);
				// 1. walk up the column: ground, then the levels above it
				double loZ = zs, loT = tg - 273.15;
				double iso = GRIB_NOTDEF;
				bool aboveZero = loT > 0;
				for (int k=0; k<n; k++) {
					if (z[k] <= zs + 10.0)
						continue;       // below the model ground
					double hz = z[k], ht = t[k] - 273.15;
					if (loT > 0 && ht <= 0)
						iso = loZ + (hz - loZ) * loT / (loT - ht);
					aboveZero = aboveZero || ht > 0;
					loZ = hz;
					loT = ht;
				}
				// 2. below 0 deg C down to the ground: the ground
				if (!GribDataIsDef(iso) && !aboveZero)
					iso = zs;
				rec->setValue (i, j, iso);
			}
		storeRecordInMap (rec);
	}
}
//----------------------------------------------------------------------------
double GribReader::computeDewPoint (double lon, double lat, time_t now)
{
	double dewpoint = GRIB_NOTDEF;

	GribRecord *recTempDew =  getRecord (DataCode(GRB_DEWPOINT,LV_ABOV_GND,2), now);
	if (recTempDew != nullptr)
	{
		// GRIB file contains dew point data
		dewpoint = recTempDew->getInterpolatedValue(lon, lat);
	}
	else
	{
		// Compute dew point with Magnus-Tetens formula
		GribRecord *recTemp =  getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2), now);
		GribRecord *recHumid = getRecord (DataCode(GRB_HUMID_REL,LV_ABOV_GND,2), now);
		if (recTemp && recHumid) {
			double temp = recTemp->getInterpolatedValue   (lon, lat);
			double humid = recHumid->getInterpolatedValue (lon, lat);
			dewpoint = DataRecordAbstract::dewpointHardy (temp, humid);
		}
	}
	return dewpoint;
}
//-------------------------------------------------------
double GribReader::computeHumidRel (double lon, double lat, time_t now)
{
	double hr = GRIB_NOTDEF;
	GribRecord *recHR =  getRecord (DataCode(GRB_HUMID_REL,LV_ABOV_GND,2), now);
	if (recHR != nullptr)
	{  // GRIB file contains HR
		hr = recHR->getInterpolatedValue(lon, lat);
	}
	else
	{  // Compute HR from HS
		GribRecord *recTemp =  getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2), now);
		GribRecord *recHS = getRecord (DataCode(GRB_HUMID_SPEC,LV_ABOV_GND,2), now);
		if (recTemp && recHS) {
			double tempK = recTemp->getInterpolatedValue   (lon, lat);
			double hs = recHS->getInterpolatedValue (lon, lat);
			hr = Therm::relHumidFromSpecific (tempK, hs);
		}
	}
	return hr;
}

//---------------------------------------------------
int GribReader::getDewpointDataStatus(int /*levelType*/,int /*levelValue*/)
{
	return dewpointDataStatus;
}

//---------------------------------------------------
int GribReader::getTotalNumberOfGribRecords() {
	int nb=0;
	for (auto const & it : mapGribRecords)
	{
		nb += it.second->size();
	}
	return nb;
}

//---------------------------------------------------
std::vector<std::shared_ptr<GribRecord>> *  GribReader::getFirstNonEmptyList()
{
    std::vector<std::shared_ptr<GribRecord>> *ls = nullptr;
	for (auto it=mapGribRecords.begin(); ls==nullptr && it!=mapGribRecords.end(); ++it)
	{
		if (!(*it).second->empty())
			ls = (*it).second;
	}
	return ls;
}

//---------------------------------------------------
int GribReader::getNumberOfGribRecords (DataCode dtc)
{
	auto liste = getListOfGribRecords (dtc);
	if (liste != nullptr)
		return liste->size();
	return 0;
}

//---------------------------------------------------------------------
std::vector<std::shared_ptr<GribRecord>> * GribReader::getListOfGribRecords (DataCode dtc)
{
	auto key = GribRecord::makeKey (dtc.dataType, dtc.levelType, dtc.levelValue);
	if (mapGribRecords.find(key) != mapGribRecords.end())
		return mapGribRecords[key];

    return nullptr;
}
//---------------------------------------------------------------------------
double  GribReader::getDateInterpolatedValue (
						DataCode dtc, double lon, double lat, time_t date)
{
	if (dtc.dataType == GRB_DEWPOINT) {
		if (dtc.levelType==LV_ABOV_GND && dtc.levelValue==2)
			return computeDewPoint(lon, lat, date);
	}
	else {
		GribRecord *rec = getRecord (dtc, date);
		if ( rec != nullptr)
			return rec->getInterpolatedValue (lon, lat);
	}
	return GRIB_NOTDEF;
}

//---------------------------------------------------------------------------
double  GribReader::get2DatesInterpolatedValue (
				DataCode dtc, double lon, double lat, time_t date)
{
	GribRecord *before, *after;
	findGribsAroundDate (dtc, date, &before, &after);
	return get2GribsInterpolatedValueByDate (lon, lat, date, before, after);
}
//------------------------------------------------------------------
void GribReader::findGribsAroundDate (DataCode dtc, time_t date,
							GribRecord **before, GribRecord **after)
{
	// Cherche les GribRecord qui encadrent la date
	auto ls = getListOfGribRecords (dtc);
    *before = nullptr;
    *after  = nullptr;
	zuint nb = ls->size();
    for (zuint i=0; i<nb && *before==nullptr && *after==nullptr; i++)
	{
		GribRecord *rec = (*ls)[i].get();
		assert(rec->isOk());
		if (rec->getRecordCurrentDate() == date) {
			*before = rec;
			*after = rec;
		}
		else if (rec->getRecordCurrentDate() < date) {
			*before = rec;
		}
        else if (rec->getRecordCurrentDate() > date  &&  *before != nullptr) {
			*after = rec;
		}
	}
}
//------------------------------------------------------------------
double 	GribReader::get2GribsInterpolatedValueByDate (
				double lon, double lat, time_t date,
				GribRecord *before, GribRecord *after)
{
	double val = GRIB_NOTDEF;
    if (before!=nullptr && after!=nullptr) {
		if (before == after) {
			val = before->getInterpolatedValue(lon, lat);
		}
		else {
			time_t t1 = before->getRecordCurrentDate();
			time_t t2 = after->getRecordCurrentDate();
			if (t1 == t2) {
				val = before->getInterpolatedValue(lon, lat);
			}
			else {
				double v1 = before->getInterpolatedValue(lon, lat);
				double v2 = after->getInterpolatedValue(lon, lat);
				if (GribDataIsDef(v1) && GribDataIsDef(v2)) {
					double k  = fabs( (double)(date-t1)/(t2-t1) );
					val = (1.0-k)*v1 + k*v2;
				}
			}
		}
	}
	return val;
}

//---------------------------------------------------
// Rectangle of the area covered by the data
bool GribReader::getZoneExtension (double *x0,double *y0, double *x1,double *y1)
{
    if (ok) {
        *x0 = getXmin();
		*y0 = getYmin ();
        *x1 = getXmax();
		*y1 = getYmax ();
        return true;
    }

    return false;
}
//---------------------------------------------------
// Premier GribRecord trouvé (pour récupérer la grille)
GribRecord * GribReader::getFirstGribRecord()
{
    auto ls = getFirstNonEmptyList();
    if (ls == nullptr) {
    	return nullptr;
	}
	GribRecord *ret = ls->at(0).get();
	assert(ret->isOk());
	return ret;
}
//---------------------------------------------------
// Premier GribRecord (par date) pour un type donné
GribRecord * GribReader::getFirstGribRecord (DataCode dtc)
{
	std::set<time_t>::iterator it;
	GribRecord *rec = nullptr;
	for (it=setAllDates.begin(); rec== nullptr && it!=setAllDates.end(); ++it)
	{
		time_t date = *it;
		rec = getRecord (dtc, date);
	}
	return rec;
}

//---------------------------------------------------
GribRecord * GribReader::getRecord (DataCode dtc, time_t date)
{
    auto ls = getListOfGribRecords (dtc);
    GribRecord *res = nullptr;
    if (ls != nullptr) {
        // Cherche le premier enregistrement à la bonne date
        zuint nb = ls->size();
        for (zuint i=0; i<nb && res==nullptr; i++) {
        	GribRecord *p = (*ls)[i].get();
            if (p->isOk() && p->getRecordCurrentDate() == date) {
                res = p;
			}
        }
    }
    return res;
}

//-------------------------------------------------------
// Génère la liste des dates pour lesquelles des prévisions existent
void GribReader::createListDates()
{   // Le set assure l'ordre et l'unicité des dates
    setAllDates.clear();
	for (auto const & it : mapGribRecords )
	{
		std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
		for (auto & l : *ls) {
			assert(l->isOk());
			setAllDates.insert( l->getRecordCurrentDate() );
		}
	}
}


//-------------------------------------------------------------------------------
// Lecture complète d'un fichier GRIB
//-------------------------------------------------------------------------------
void GribReader::openFilePriv (const QString& fname, int nbrecs)
{
//     debug("Open file: %s", fname.c_str());
    fileName = fname;
    ok = false;
    clean_all_vectors();
    //--------------------------------------------------------
    // Ouverture du fichier
    //--------------------------------------------------------
    file = zu_open (qPrintable(fname), "rb", ZU_COMPRESS_AUTO);
    if (file == nullptr) {
        erreur("Can't open file: %s", qPrintable(fname));
        return;
    }
    
	emit newMessage (LongTaskMessage::LTASK_OPEN_FILE);
    if (nbrecs > 0) {
		emit newMessage (LongTaskMessage::LTASK_PREPARE_MAPS);
		readGribFileContent (nbrecs);
	}
	else {
		ok = false;
	}
	zu_close (file);
}
//-------------------------------------------------------------------------------
// int GribReader::countGribRecords (ZUFILE *f, LongTaskProgress *taskProgress)
// {
// 	long fsize = zu_filesize(f);
// 	long i=0;
// 	int nb=0, j=0;
// 	char c;
// 	// count 'GRIB' patterns
// 	zu_rewind (f);
// 	while (taskProgress->continueDownload &&  zu_read (f, &c, 1) == 1) {
// 		i ++;
// 		if (i%1000 == 1)
// 			taskProgress->setValue ((int)(100.0*i/fsize));
// 		
// 		if (nb==0 && i>4) {
// 			break;	// not a grib file
// 		}
// 		
// 		if (  (j==0 && c=='G')
// 			||(j==1 && c=='R')
// 			||(j==2 && c=='I')
// 			||(j==3 && c=='B') )
// 			j ++;
// 		else
// 			j = 0;
// 		if (j == 4) {
// 			nb ++;
// 			j = 0;
// 		}
// 	}
// 	if (! taskProgress->continueDownload)
// 		nb = 0;
// 	zu_rewind (f);
// 	return nb;
// }
//-------------------------------------------------------------------------------
int GribReader::countGribRecords (ZUFILE *f)
{
	//qint64 fsize = zu_filesize(f);
	qint64 i=0;
	qint64 nb=0, j=0;
	char c;
	// count 'GRIB' patterns
	const int sizebuf = 300000;
	int nblus;
	char buf[sizebuf];
	zu_rewind (f);
	while (continueDownload && (nblus=zu_read(f,buf,sizebuf))>0) {
		for (i=0; i<nblus; i++) {
			c = buf[i];
			if (  (j==0 && c=='G')
				||(j==1 && c=='R')
				||(j==2 && c=='I')
				||(j==3 && c=='B') ) {
				j ++;
			}
			else if (j == 4) {
				nb ++;
				j = 0;
			}
			else {
				j = 0;
			}
		}
	}
	if (! continueDownload)
		nb = 0;
	zu_rewind (f);
	return nb;
}

//---------------------------------------------------------------------------------
time_t  GribReader::getRefDateForData (const DataCode &dtc)
{
	GribRecord *rec = getFirstGribRecord (dtc);
	if (rec)
		return rec->getRecordRefDate ();

    return 0;
}

//------------------------------------------------------------
time_t  GribReader::getFirstRefDate ()
{
	time_t t, t2;
	std::set<DataCode> all = getAllDataCode ();
	t = 0;
	for (auto dtc : all) {
			t2 = getRefDateForData (dtc); 
		if (t==0 || (t2!=0 && t>t2)) {
			t = t2;
		}
	}
	return t;
}

//------------------------------------------------------------
time_t  GribReader::getRefDateForDataCenter (const DataCenterModel &dcm)
{
	time_t t, t2;
	t = 0;
	for (auto const & it : mapGribRecords)
	{
		std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
		for (auto & l : *ls) {
			if (l->getDataCenterModel() == dcm) {
				t2 = l->getRecordRefDate (); 
				if (t==0 || (t2!=0 && t>t2)) {
					t = t2;
				}
			}
		}
		
	}
	return t;
}

//---------------------------------------------------------------------------------
void GribReader::analyseRecords ()
{
	// Make a speed wind gust record from a vx and a vy records
	// TODO : display also gust direction
	Altitude alt (LV_ABOV_GND, 10);
	if (hasData(DataCode(GRB_WIND_GUST, alt)))
		return;

	DataCode dtcx (GRB_WIND_GUST_VX, alt);
	DataCode dtcy (GRB_WIND_GUST_VY, alt);
	if (!hasData(dtcx) || !hasData(dtcy))
		return;

	for (long date : setAllDates)
	{
            GribRecord *recx = getRecord (dtcx, date);
			GribRecord *recy = getRecord (dtcy, date);
			if (recx && recy) {
				GribRecord *recGust = new GribRecord (*recx);
				// compatibility with NOAA : gust is given at the surface
				recGust->setDataCode (DataCode(GRB_WIND_GUST,LV_GND_SURF,0));
				for (int i=0; i<recx->getNi(); i++)
				{
					for (int j=0; j<recx->getNj(); j++)
					{
						double vx = recx->getValue(i,j);
						double vy = recy->getValue(i,j);
						if (GribDataIsDef(vx) && GribDataIsDef(vy)) {
							//DBG("%d %d : %g %g : %g", i,j, vx,vy, sqrt(vx*vx+vy*vy));
							recGust->setValue (i, j, sqrt(vx*vx+vy*vy));
						}
						else
							recGust->setValue(i, j, GRIB_NOTDEF);
					}
				}
				storeRecordInMap (recGust);
				//recGust->print("recGust");
			}
	}
}
