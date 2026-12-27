/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "解法・現在",
        "the solution of $A is $B|$B is the solution of $A|$A's solution is $B|$B is $A's solution",
        "the solution of $A is not $B|$B is not the solution of $A|$A's solution is not $B",
        "what is $B the solution of|what is the thing whose solution is $B",
        "what is the solution of $A|what is $A's solution|what is $A in terms of solution",
        "is the solution of $A $B|is $B the solution of $A|is $A's solution $B"
    },
    {
        "解法・過去",
        "the solution of $A was $B|$B was the solution of $A|$A's solution was $B|$B was $A's solution",
        "the solution of $A was not $B|$B was not the solution of $A|$A's solution was not $B",
        "what was $B the solution of|what was the thing whose solution was $B",
        "what was the solution of $A|what was $A's solution|what was $A in terms of solution",
        "was the solution of $A $B|was $B the solution of $A|was $A's solution $B"
    },
    {
        "要件・現在",
        "the requirement of $A is $B|$B is the requirement of $A|$A's requirement is $B|$B is $A's requirement",
        "the requirement of $A is not $B|$B is not the requirement of $A|$A's requirement is not $B",
        "what is $B the requirement of|what is the thing whose requirement is $B",
        "what is the requirement of $A|what is $A's requirement|what is $A in terms of requirement",
        "is the requirement of $A $B|is $B the requirement of $A|is $A's requirement $B"
    },
    {
        "要件・過去",
        "the requirement of $A was $B|$B was the requirement of $A|$A's requirement was $B|$B was $A's requirement",
        "the requirement of $A was not $B|$B was not the requirement of $A|$A's requirement was not $B",
        "what was $B the requirement of|what was the thing whose requirement was $B",
        "what was the requirement of $A|what was $A's requirement|what was $A in terms of requirement",
        "was the requirement of $A $B|was $B the requirement of $A|was $A's requirement $B"
    },
    {
        "条件・現在",
        "the condition of $A is $B|$B is the condition of $A|$A's condition is $B|$B is $A's condition",
        "the condition of $A is not $B|$B is not the condition of $A|$A's condition is not $B",
        "what is $B the condition of|what is the thing whose condition is $B",
        "what is the condition of $A|what is $A's condition|what is $A in terms of condition",
        "is the condition of $A $B|is $B the condition of $A|is $A's condition $B"
    },
    {
        "条件・過去",
        "the condition of $A was $B|$B was the condition of $A|$A's condition was $B|$B was $A's condition",
        "the condition of $A was not $B|$B was not the condition of $A|$A's condition was not $B",
        "what was $B the condition of|what was the thing whose condition was $B",
        "what was the condition of $A|what was $A's condition|what was $A in terms of condition",
        "was the condition of $A $B|was $B the condition of $A|was $A's condition $B"
    },
    {
        "理由・現在",
        "the reason of $A is $B|$B is the reason of $A|$A's reason is $B|$B is $A's reason",
        "the reason of $A is not $B|$B is not the reason of $A|$A's reason is not $B",
        "what is $B the reason of|what is the thing whose reason is $B",
        "what is the reason of $A|what is $A's reason|what is $A in terms of reason",
        "is the reason of $A $B|is $B the reason of $A|is $A's reason $B"
    },
    {
        "理由・過去",
        "the reason of $A was $B|$B was the reason of $A|$A's reason was $B|$B was $A's reason",
        "the reason of $A was not $B|$B was not the reason of $A|$A's reason was not $B",
        "what was $B the reason of|what was the thing whose reason was $B",
        "what was the reason of $A|what was $A's reason|what was $A in terms of reason",
        "was the reason of $A $B|was $B the reason of $A|was $A's reason $B"
    },
    {
        "素材・現在",
        "the material of $A is $B|$B is the material of $A|$A's material is $B|$B is $A's material",
        "the material of $A is not $B|$B is not the material of $A|$A's material is not $B",
        "what is $B the material of|what is the thing whose material is $B",
        "what is the material of $A|what is $A's material|what is $A in terms of material",
        "is the material of $A $B|is $B the material of $A|is $A's material $B"
    },
    {
        "素材・過去",
        "the material of $A was $B|$B was the material of $A|$A's material was $B|$B was $A's material",
        "the material of $A was not $B|$B was not the material of $A|$A's material was not $B",
        "what was $B the material of|what was the thing whose material was $B",
        "what was the material of $A|what was $A's material|what was $A in terms of material",
        "was the material of $A $B|was $B the material of $A|was $A's material $B"
    },
    {
        "色・現在",
        "the color of $A is $B|$B is the color of $A|$A's color is $B|$B is $A's color",
        "the color of $A is not $B|$B is not the color of $A|$A's color is not $B",
        "what is $B the color of|what is the thing whose color is $B",
        "what is the color of $A|what is $A's color|what is $A in terms of color",
        "is the color of $A $B|is $B the color of $A|is $A's color $B"
    },
    {
        "色・過去",
        "the color of $A was $B|$B was the color of $A|$A's color was $B|$B was $A's color",
        "the color of $A was not $B|$B was not the color of $A|$A's color was not $B",
        "what was $B the color of|what was the thing whose color was $B",
        "what was the color of $A|what was $A's color|what was $A in terms of color",
        "was the color of $A $B|was $B the color of $A|was $A's color $B"
    },
    {
        "主色・現在",
        "the main color of $A is $B|$B is the main color of $A|$A's main color is $B|$B is $A's main color",
        "the main color of $A is not $B|$B is not the main color of $A|$A's main color is not $B",
        "what is $B the main color of|what is the thing whose main color is $B",
        "what is the main color of $A|what is $A's main color|what is $A in terms of main color",
        "is the main color of $A $B|is $B the main color of $A|is $A's main color $B"
    },
    {
        "主色・過去",
        "the main color of $A was $B|$B was the main color of $A|$A's main color was $B|$B was $A's main color",
        "the main color of $A was not $B|$B was not the main color of $A|$A's main color was not $B",
        "what was $B the main color of|what was the thing whose main color was $B",
        "what was the main color of $A|what was $A's main color|what was $A in terms of main color",
        "was the main color of $A $B|was $B the main color of $A|was $A's main color $B"
    },
    {
        "形状・現在",
        "the shape of $A is $B|$B is the shape of $A|$A's shape is $B|$B is $A's shape",
        "the shape of $A is not $B|$B is not the shape of $A|$A's shape is not $B",
        "what is $B the shape of|what is the thing whose shape is $B",
        "what is the shape of $A|what is $A's shape|what is $A in terms of shape",
        "is the shape of $A $B|is $B the shape of $A|is $A's shape $B"
    },
    {
        "形状・過去",
        "the shape of $A was $B|$B was the shape of $A|$A's shape was $B|$B was $A's shape",
        "the shape of $A was not $B|$B was not the shape of $A|$A's shape was not $B",
        "what was $B the shape of|what was the thing whose shape was $B",
        "what was the shape of $A|what was $A's shape|what was $A in terms of shape",
        "was the shape of $A $B|was $B the shape of $A|was $A's shape $B"
    },
    {
        "寸法・現在",
        "the size of $A is $B|$B is the size of $A|$A's size is $B|$B is $A's size",
        "the size of $A is not $B|$B is not the size of $A|$A's size is not $B",
        "what is $B the size of|what is the thing whose size is $B",
        "what is the size of $A|what is $A's size|what is $A in terms of size|how big is $A",
        "is the size of $A $B|is $B the size of $A|is $A's size $B"
    },
    {
        "寸法・過去",
        "the size of $A was $B|$B was the size of $A|$A's size was $B|$B was $A's size",
        "the size of $A was not $B|$B was not the size of $A|$A's size was not $B",
        "what was $B the size of|what was the thing whose size was $B",
        "what was the size of $A|what was $A's size|what was $A in terms of size|how big was $A",
        "was the size of $A $B|was $B the size of $A|was $A's size $B"
    },
    {
        "高さ・現在",
        "the height of $A is $B|$B is the height of $A|$A's height is $B|$B is $A's height",
        "the height of $A is not $B|$B is not the height of $A|$A's height is not $B",
        "what is $B the height of|what is the thing whose height is $B",
        "what is the height of $A|what is $A's height|what is $A in terms of height|how tall is $A",
        "is the height of $A $B|is $B the height of $A|is $A's height $B"
    },
    {
        "高さ・過去",
        "the height of $A was $B|$B was the height of $A|$A's height was $B|$B was $A's height",
        "the height of $A was not $B|$B was not the height of $A|$A's height was not $B",
        "what was $B the height of|what was the thing whose height was $B",
        "what was the height of $A|what was $A's height|what was $A in terms of height|how tall was $A",
        "was the height of $A $B|was $B the height of $A|was $A's height $B"
    },
    {
        "幅・現在",
        "the width of $A is $B|$B is the width of $A|$A's width is $B|$B is $A's width",
        "the width of $A is not $B|$B is not the width of $A|$A's width is not $B",
        "what is $B the width of|what is the thing whose width is $B",
        "what is the width of $A|what is $A's width|what is $A in terms of width|how wide is $A",
        "is the width of $A $B|is $B the width of $A|is $A's width $B"
    },
    {
        "幅・過去",
        "the width of $A was $B|$B was the width of $A|$A's width was $B|$B was $A's width",
        "the width of $A was not $B|$B was not the width of $A|$A's width was not $B",
        "what was $B the width of|what was the thing whose width was $B",
        "what was the width of $A|what was $A's width|what was $A in terms of width|how wide was $A",
        "was the width of $A $B|was $B the width of $A|was $A's width $B"
    },
    {
        "長さ・現在",
        "the length of $A is $B|$B is the length of $A|$A's length is $B|$B is $A's length",
        "the length of $A is not $B|$B is not the length of $A|$A's length is not $B",
        "what is $B the length of|what is the thing whose length is $B",
        "what is the length of $A|what is $A's length|what is $A in terms of length|how long is $A",
        "is the length of $A $B|is $B the length of $A|is $A's length $B"
    },
    {
        "長さ・過去",
        "the length of $A was $B|$B was the length of $A|$A's length was $B|$B was $A's length",
        "the length of $A was not $B|$B was not the length of $A|$A's length was not $B",
        "what was $B the length of|what was the thing whose length was $B",
        "what was the length of $A|what was $A's length|what was $A in terms of length|how long was $A",
        "was the length of $A $B|was $B the length of $A|was $A's length $B"
    },
    {
        "奥行・現在",
        "the depth of $A is $B|$B is the depth of $A|$A's depth is $B|$B is $A's depth",
        "the depth of $A is not $B|$B is not the depth of $A|$A's depth is not $B",
        "what is $B the depth of|what is the thing whose depth is $B",
        "what is the depth of $A|what is $A's depth|what is $A in terms of depth|how deep is $A",
        "is the depth of $A $B|is $B the depth of $A|is $A's depth $B"
    },
    {
        "奥行・過去",
        "the depth of $A was $B|$B was the depth of $A|$A's depth was $B|$B was $A's depth",
        "the depth of $A was not $B|$B was not the depth of $A|$A's depth was not $B",
        "what was $B the depth of|what was the thing whose depth was $B",
        "what was the depth of $A|what was $A's depth|what was $A in terms of depth|how deep was $A",
        "was the depth of $A $B|was $B the depth of $A|was $A's depth $B"
    },
    {
        "厚さ・現在",
        "the thickness of $A is $B|$B is the thickness of $A|$A's thickness is $B|$B is $A's thickness",
        "the thickness of $A is not $B|$B is not the thickness of $A|$A's thickness is not $B",
        "what is $B the thickness of|what is the thing whose thickness is $B",
        "what is the thickness of $A|what is $A's thickness|what is $A in terms of thickness|how thick is $A",
        "is the thickness of $A $B|is $B the thickness of $A|is $A's thickness $B"
    },
    {
        "厚さ・過去",
        "the thickness of $A was $B|$B was the thickness of $A|$A's thickness was $B|$B was $A's thickness",
        "the thickness of $A was not $B|$B was not the thickness of $A|$A's thickness was not $B",
        "what was $B the thickness of|what was the thing whose thickness was $B",
        "what was the thickness of $A|what was $A's thickness|what was $A in terms of thickness|how thick was $A",
        "was the thickness of $A $B|was $B the thickness of $A|was $A's thickness $B"
    },
    {
        "重量・現在",
        "the weight of $A is $B|$B is the weight of $A|$A's weight is $B|$B is $A's weight",
        "the weight of $A is not $B|$B is not the weight of $A|$A's weight is not $B",
        "what is $B the weight of|what is the thing whose weight is $B",
        "what is the weight of $A|what is $A's weight|what is $A in terms of weight|how heavy is $A",
        "is the weight of $A $B|is $B the weight of $A|is $A's weight $B"
    },
    {
        "重量・過去",
        "the weight of $A was $B|$B was the weight of $A|$A's weight was $B|$B was $A's weight",
        "the weight of $A was not $B|$B was not the weight of $A|$A's weight was not $B",
        "what was $B the weight of|what was the thing whose weight was $B",
        "what was the weight of $A|what was $A's weight|what was $A in terms of weight|how heavy was $A",
        "was the weight of $A $B|was $B the weight of $A|was $A's weight $B"
    },
    {
        "質量・現在",
        "the mass of $A is $B|$B is the mass of $A|$A's mass is $B|$B is $A's mass",
        "the mass of $A is not $B|$B is not the mass of $A|$A's mass is not $B",
        "what is $B the mass of|what is the thing whose mass is $B",
        "what is the mass of $A|what is $A's mass|what is $A in terms of mass",
        "is the mass of $A $B|is $B the mass of $A|is $A's mass $B"
    },
    {
        "質量・過去",
        "the mass of $A was $B|$B was the mass of $A|$A's mass was $B|$B was $A's mass",
        "the mass of $A was not $B|$B was not the mass of $A|$A's mass was not $B",
        "what was $B the mass of|what was the thing whose mass was $B",
        "what was the mass of $A|what was $A's mass|what was $A in terms of mass",
        "was the mass of $A $B|was $B the mass of $A|was $A's mass $B"
    },
    {
        "容量・現在",
        "the capacity of $A is $B|$B is the capacity of $A|$A's capacity is $B|$B is $A's capacity",
        "the capacity of $A is not $B|$B is not the capacity of $A|$A's capacity is not $B",
        "what is $B the capacity of|what is the thing whose capacity is $B",
        "what is the capacity of $A|what is $A's capacity|what is $A in terms of capacity",
        "is the capacity of $A $B|is $B the capacity of $A|is $A's capacity $B"
    },
    {
        "容量・過去",
        "the capacity of $A was $B|$B was the capacity of $A|$A's capacity was $B|$B was $A's capacity",
        "the capacity of $A was not $B|$B was not the capacity of $A|$A's capacity was not $B",
        "what was $B the capacity of|what was the thing whose capacity was $B",
        "what was the capacity of $A|what was $A's capacity|what was $A in terms of capacity",
        "was the capacity of $A $B|was $B the capacity of $A|was $A's capacity $B"
    },
    {
        "体積・現在",
        "the volume of $A is $B|$B is the volume of $A|$A's volume is $B|$B is $A's volume",
        "the volume of $A is not $B|$B is not the volume of $A|$A's volume is not $B",
        "what is $B the volume of|what is the thing whose volume is $B",
        "what is the volume of $A|what is $A's volume|what is $A in terms of volume",
        "is the volume of $A $B|is $B the volume of $A|is $A's volume $B"
    },
    {
        "体積・過去",
        "the volume of $A was $B|$B was the volume of $A|$A's volume was $B|$B was $A's volume",
        "the volume of $A was not $B|$B was not the volume of $A|$A's volume was not $B",
        "what was $B the volume of|what was the thing whose volume was $B",
        "what was the volume of $A|what was $A's volume|what was $A in terms of volume",
        "was the volume of $A $B|was $B the volume of $A|was $A's volume $B"
    },
    {
        "速度・現在",
        "the speed of $A is $B|$B is the speed of $A|$A's speed is $B|$B is $A's speed",
        "the speed of $A is not $B|$B is not the speed of $A|$A's speed is not $B",
        "what is $B the speed of|what is the thing whose speed is $B",
        "what is the speed of $A|what is $A's speed|what is $A in terms of speed|how fast is $A",
        "is the speed of $A $B|is $B the speed of $A|is $A's speed $B"
    },
    {
        "速度・過去",
        "the speed of $A was $B|$B was the speed of $A|$A's speed was $B|$B was $A's speed",
        "the speed of $A was not $B|$B was not the speed of $A|$A's speed was not $B",
        "what was $B the speed of|what was the thing whose speed was $B",
        "what was the speed of $A|what was $A's speed|what was $A in terms of speed|how fast was $A",
        "was the speed of $A $B|was $B the speed of $A|was $A's speed $B"
    },
    {
        "温度・現在",
        "the temperature of $A is $B|$B is the temperature of $A|$A's temperature is $B|$B is $A's temperature",
        "the temperature of $A is not $B|$B is not the temperature of $A|$A's temperature is not $B",
        "what is $B the temperature of|what is the thing whose temperature is $B",
        "what is the temperature of $A|what is $A's temperature|what is $A in terms of temperature",
        "is the temperature of $A $B|is $B the temperature of $A|is $A's temperature $B"
    },
    {
        "温度・過去",
        "the temperature of $A was $B|$B was the temperature of $A|$A's temperature was $B|$B was $A's temperature",
        "the temperature of $A was not $B|$B was not the temperature of $A|$A's temperature was not $B",
        "what was $B the temperature of|what was the thing whose temperature was $B",
        "what was the temperature of $A|what was $A's temperature|what was $A in terms of temperature",
        "was the temperature of $A $B|was $B the temperature of $A|was $A's temperature $B"
    },
    {
        "年齢・現在",
        "the age of $A is $B|$B is the age of $A|$A's age is $B|$B is $A's age",
        "the age of $A is not $B|$B is not the age of $A|$A's age is not $B",
        "what is $B the age of|what is the thing whose age is $B",
        "what is the age of $A|what is $A's age|what is $A in terms of age|how old is $A",
        "is the age of $A $B|is $B the age of $A|is $A's age $B"
    },
    {
        "年齢・過去",
        "the age of $A was $B|$B was the age of $A|$A's age was $B|$B was $A's age",
        "the age of $A was not $B|$B was not the age of $A|$A's age was not $B",
        "what was $B the age of|what was the thing whose age was $B",
        "what was the age of $A|what was $A's age|what was $A in terms of age|how old was $A",
        "was the age of $A $B|was $B the age of $A|was $A's age $B"
    },
    {
        "価格・現在",
        "the price of $A is $B|$B is the price of $A|$A's price is $B|$B is $A's price",
        "the price of $A is not $B|$B is not the price of $A|$A's price is not $B",
        "what is $B the price of|what is the thing whose price is $B",
        "what is the price of $A|what is $A's price|what is $A in terms of price|how much is $A",
        "is the price of $A $B|is $B the price of $A|is $A's price $B"
    },
    {
        "価格・過去",
        "the price of $A was $B|$B was the price of $A|$A's price was $B|$B was $A's price",
        "the price of $A was not $B|$B was not the price of $A|$A's price was not $B",
        "what was $B the price of|what was the thing whose price was $B",
        "what was the price of $A|what was $A's price|what was $A in terms of price|how much was $A",
        "was the price of $A $B|was $B the price of $A|was $A's price $B"
    },
    {
        "原価・現在",
        "the cost of $A is $B|$B is the cost of $A|$A's cost is $B|$B is $A's cost",
        "the cost of $A is not $B|$B is not the cost of $A|$A's cost is not $B",
        "what is $B the cost of|what is the thing whose cost is $B",
        "what is the cost of $A|what is $A's cost|what is $A in terms of cost|how much is $A",
        "is the cost of $A $B|is $B the cost of $A|is $A's cost $B"
    },
    {
        "原価・過去",
        "the cost of $A was $B|$B was the cost of $A|$A's cost was $B|$B was $A's cost",
        "the cost of $A was not $B|$B was not the cost of $A|$A's cost was not $B",
        "what was $B the cost of|what was the thing whose cost was $B",
        "what was the cost of $A|what was $A's cost|what was $A in terms of cost|how much was $A",
        "was the cost of $A $B|was $B the cost of $A|was $A's cost $B"
    },
    {
        "距離・現在",
        "the distance of $A is $B|$B is the distance of $A|$A's distance is $B|$B is $A's distance",
        "the distance of $A is not $B|$B is not the distance of $A|$A's distance is not $B",
        "what is $B the distance of|what is the thing whose distance is $B",
        "what is the distance of $A|what is $A's distance|what is $A in terms of distance",
        "is the distance of $A $B|is $B the distance of $A|is $A's distance $B"
    },
    {
        "距離・過去",
        "the distance of $A was $B|$B was the distance of $A|$A's distance was $B|$B was $A's distance",
        "the distance of $A was not $B|$B was not the distance of $A|$A's distance was not $B",
        "what was $B the distance of|what was the thing whose distance was $B",
        "what was the distance of $A|what was $A's distance|what was $A in terms of distance",
        "was the distance of $A $B|was $B the distance of $A|was $A's distance $B"
    },
    {
        "所要時間・現在",
        "the duration of $A is $B|$B is the duration of $A|$A's duration is $B|$B is $A's duration",
        "the duration of $A is not $B|$B is not the duration of $A|$A's duration is not $B",
        "what is $B the duration of|what is the thing whose duration is $B",
        "what is the duration of $A|what is $A's duration|what is $A in terms of duration",
        "is the duration of $A $B|is $B the duration of $A|is $A's duration $B"
    },
    {
        "所要時間・過去",
        "the duration of $A was $B|$B was the duration of $A|$A's duration was $B|$B was $A's duration",
        "the duration of $A was not $B|$B was not the duration of $A|$A's duration was not $B",
        "what was $B the duration of|what was the thing whose duration was $B",
        "what was the duration of $A|what was $A's duration|what was $A in terms of duration",
        "was the duration of $A $B|was $B the duration of $A|was $A's duration $B"
    },
    {
        "開始日・現在",
        "the start date of $A is $B|$B is the start date of $A|$A's start date is $B|$B is $A's start date",
        "the start date of $A is not $B|$B is not the start date of $A|$A's start date is not $B",
        "what is $B the start date of|what is the thing whose start date is $B",
        "what is the start date of $A|what is $A's start date|what is $A in terms of start date",
        "is the start date of $A $B|is $B the start date of $A|is $A's start date $B"
    },
    {
        "開始日・過去",
        "the start date of $A was $B|$B was the start date of $A|$A's start date was $B|$B was $A's start date",
        "the start date of $A was not $B|$B was not the start date of $A|$A's start date was not $B",
        "what was $B the start date of|what was the thing whose start date was $B",
        "what was the start date of $A|what was $A's start date|what was $A in terms of start date",
        "was the start date of $A $B|was $B the start date of $A|was $A's start date $B"
    },
};
HC_TABLE(properties3)
