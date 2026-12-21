/* SPDX-License-Identifier: Apache-2.0 */
#include "値.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TEXT(x) (MdText){(const unsigned char *)(x),sizeof(x)-1}
int main(void){
    char h[65],*json=NULL;
    assert(md_sha256((const unsigned char*)"abc",3,h)==MD_OK);
    assert(strcmp(h,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")==0);
    MdValue a={.type=MD_STRING,.as.text=TEXT("日本語\n\0")};
    MdValue b={.type=MD_FLOAT,.as.real=-0.0};
    const MdValue *items[]={&a,&b};
    MdValue tuple={.type=MD_TUPLE,.as.sequence={items,2}};
    assert(md_immutable_value(&tuple));
    assert(md_normalize_value(&tuple,&json)==MD_OK);
    assert(strcmp(json,"{\"組\":[\"日本語\\n\\u0000\",{\"実数\":\"-0x0.0p+0\"}]}")==0);
    free(json);
    MdValue list={.type=MD_LIST,.as.sequence={items,2}};
    assert(!md_immutable_value(&list));
    MdValue invalid={.type=MD_FLOAT,.as.real=INFINITY};
    assert(md_normalize_value(&invalid,&json)==MD_INVALID);
    const MdValue *cycle_items[]={&tuple};
    tuple.as.sequence.items=cycle_items;tuple.as.sequence.count=1;
    assert(md_normalize_value(&tuple,&json)==MD_INVALID);
    assert(!md_immutable_value(&tuple));
    puts("C17 value and signature tests passed");
}
