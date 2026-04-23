#include "OVpAvframeSmartPointer.h"

OVpAvframeSmartPointer::OVpAvframeSmartPointer():ref(0)
{
    this->pkt = NULL;
	this->len = 0; 
	freeType = 0;
}

void OVpAvframeSmartPointer::setPacket(AVFrame *pkt, int len, int free)
{
    if(pkt != NULL){
        ref = 1;
        this->pkt = pkt;
    }

	this->len = len;
	freeType = free;
}

OVpAvframeSmartPointer::~OVpAvframeSmartPointer()
{
	if (pkt != NULL) {
		if (freeType == 0)
			av_frame_unref(pkt);
		else
		{
			if (pkt->data && pkt->data[0])
			{
				av_free(pkt->data[0]);
			}
		}		
		av_frame_free(&pkt);
		pkt = NULL;
    }
}


char* OVpAvframeSmartPointer::getData()
{
    char *data = NULL;
    if(ref.load() != 0){
        if(pkt != NULL){
            data = (char*)pkt->data;
        }
    }
    return data;
}

int OVpAvframeSmartPointer::getDataLen()
{
	return this->len;
}

int* OVpAvframeSmartPointer::getDataLinesize() // suchuhui note : implement : should get a graceful way to remove getDataLinesize function because it doesn't belong to smart pointer
{
	int* ls = 0;
	if (ref.load() != 0) {
		if (pkt != NULL)
		{
			ls = pkt->linesize;
		}
	}
	return ls;
}

int* OVpAvframeSmartPointer::getDataLinesizeSignal()
{
	int *ls = NULL;
	if (ref.load() != 0) {
		if (pkt != NULL)
		{
			ls = pkt->linesize;
		}
	}
	return ls;
}

void OVpAvframeSmartPointer::refer()
{
    ++ref;
}

void OVpAvframeSmartPointer::defer()
{	
    int c = (--ref);
    if(c <= 0){
        delete this;
    }	
}

