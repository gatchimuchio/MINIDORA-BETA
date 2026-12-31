/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_transform.h"
static bool endings(const char*s,const char*const*x,size_t n){
    size_t a=strlen(s);
    for(size_t i=0;i<n;i++){size_t b=strlen(x[i]);if(a>=b&&!strcmp(s+a-b,x[i]))return true;}
    return false;
}
/* Preserve the value verbatim; add an appropriate grammatical boundary
 * rather than the legacy unconditional verb + です construction. */
const char *ja_surface_end(const char*r,const char*v){
    static const char*const complete[]={"。","？","！","?","!","です","ます","である","でした","ました","ません"};
    static const char*const verbs[]={"する","した","される","された","している","していた","していない","できる","できない","用いる","行う","持つ","含む","防ぐ","測る","表す","示す","求める","設ける","生じる","生じない","起こる","変わる","なる","増える","減る","得る","られる","受ける","与える","保つ","使う","伝える","作る","取る","選ぶ","読む","書く","つなぐ","運ぶ","働く","ある","ない"};
    if(!v||!*v||strchr(v,'\n'))return "";
    if(endings(v,complete,5))return "";
    if(endings(v,complete+5,sizeof complete/sizeof*complete-5))return "。";
    if(endings(v,verbs,sizeof verbs/sizeof*verbs)){
        if(chat_equal(r,"用途")||chat_equal(r,"原理")||chat_equal(r,"原因")||chat_equal(r,"制約")||chat_equal(r,"利点")||chat_equal(r,"リスク"))return "ことです。";
        return "。";
    }
    return "です。";
}
