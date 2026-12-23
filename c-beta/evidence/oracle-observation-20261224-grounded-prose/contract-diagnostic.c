/* Development-only observation of source/output ownership. Compile
 * against either revision's chat objects, not the product executable. */
#include "chat_internal.h"
int main(void){
    const char *inputs[]={
        "What is a device that contains the word 'Cedar'?",
        "Write a report about a device that contains the word 'Cedar'.",
        "Write a report about a device including the word 'Cedar'.",
        "Write a sentence that contains the word 'Cedar'.",
        "Write a sentence using the word 'Cedar'.",
        "Explain pump. It should withstand pressure.",
        "Write a paragraph about pump. It must contain exactly six words.",
        "Compare two devices with the word 'Cedar'.",
        "Write a report: Result: Use exactly two words."
    };
    for(size_t i=0;i<sizeof inputs/sizeof *inputs;i++){
        OutContract c={0};if(!contract_parse(inputs[i],&c))return 1;
        printf("input=%s\nhandled=%d owner=%u rules=%zu unparsed=%d request=%s\n\n",inputs[i],(int)c.handled,c.owner,c.rule_count,(int)c.unparsed_constraint,c.request?c.request:inputs[i]);
        contract_free(&c);
    }
    return 0;
}
