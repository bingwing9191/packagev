#include "OVpDataSmartPointer.h"

OVpDataSmartPointer::OVpDataSmartPointer() : ref(0)
{
    this->pkt = NULL;
    this->buf = NULL;
    this->len = 0;
}

void OVpDataSmartPointer::setPacket(AVPacket *pkt)
{
    if(buf != NULL){
        delete [] buf;
    }
    if(pkt != NULL){
        ref = 1;
        this->pkt = pkt;
        len = this->pkt->size;
    }
}

int OVpDataSmartPointer::setBuf(int len)
{
    if(pkt != NULL){
        av_packet_unref(pkt);
        av_free(pkt);
    }
    buf = new char[len];
    if(buf == NULL){
        return -1;
    }
    ref = 1;
    this->len = len;
    return 0;
}

OVpDataSmartPointer::~OVpDataSmartPointer()
{
    if(pkt != NULL){
        av_packet_unref(pkt);
        av_free(pkt);
    }
    if(buf != NULL){
        delete[] buf;
    }
}

char* OVpDataSmartPointer::getData()
{
    char *data = NULL;
    if(ref.load() != 0){
        if(pkt != NULL){
            data = (char*)pkt->data;
        }else if(buf != NULL){
            data = buf;
        }
    }
    return data;
}

int OVpDataSmartPointer::getDataLen()
{
    int len  = 0;
    if(ref.load() != 0){
        len = this->len;
    }
    return len;
}

int* OVpDataSmartPointer::getDataLinesize()
{
	// suchuhu note : not implenetetd yet.
	return NULL;
}

void OVpDataSmartPointer::refer()
{
    ++ref;
}

void OVpDataSmartPointer::defer()
{
	int c = (--ref);
	if (c <= 0) {
		delete this;
	}
}

