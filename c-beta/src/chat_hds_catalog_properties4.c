/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "終了日・現在",
        "the end date of $A is $B|$B is the end date of $A|$A's end date is $B|$B is $A's end date",
        "the end date of $A is not $B|$B is not the end date of $A|$A's end date is not $B",
        "what is $B the end date of|what is the thing whose end date is $B",
        "what is the end date of $A|what is $A's end date|what is $A in terms of end date",
        "is the end date of $A $B|is $B the end date of $A|is $A's end date $B"
    },
    {
        "終了日・過去",
        "the end date of $A was $B|$B was the end date of $A|$A's end date was $B|$B was $A's end date",
        "the end date of $A was not $B|$B was not the end date of $A|$A's end date was not $B",
        "what was $B the end date of|what was the thing whose end date was $B",
        "what was the end date of $A|what was $A's end date|what was $A in terms of end date",
        "was the end date of $A $B|was $B the end date of $A|was $A's end date $B"
    },
    {
        "期日・現在",
        "the deadline of $A is $B|$B is the deadline of $A|$A's deadline is $B|$B is $A's deadline",
        "the deadline of $A is not $B|$B is not the deadline of $A|$A's deadline is not $B",
        "what is $B the deadline of|what is the thing whose deadline is $B",
        "what is the deadline of $A|what is $A's deadline|what is $A in terms of deadline",
        "is the deadline of $A $B|is $B the deadline of $A|is $A's deadline $B"
    },
    {
        "期日・過去",
        "the deadline of $A was $B|$B was the deadline of $A|$A's deadline was $B|$B was $A's deadline",
        "the deadline of $A was not $B|$B was not the deadline of $A|$A's deadline was not $B",
        "what was $B the deadline of|what was the thing whose deadline was $B",
        "what was the deadline of $A|what was $A's deadline|what was $A in terms of deadline",
        "was the deadline of $A $B|was $B the deadline of $A|was $A's deadline $B"
    },
    {
        "開催日・現在",
        "the date of $A is $B|$B is the date of $A|$A's date is $B|$B is $A's date",
        "the date of $A is not $B|$B is not the date of $A|$A's date is not $B",
        "what is $B the date of|what is the thing whose date is $B",
        "what is the date of $A|what is $A's date|what is $A in terms of date",
        "is the date of $A $B|is $B the date of $A|is $A's date $B"
    },
    {
        "開催日・過去",
        "the date of $A was $B|$B was the date of $A|$A's date was $B|$B was $A's date",
        "the date of $A was not $B|$B was not the date of $A|$A's date was not $B",
        "what was $B the date of|what was the thing whose date was $B",
        "what was the date of $A|what was $A's date|what was $A in terms of date",
        "was the date of $A $B|was $B the date of $A|was $A's date $B"
    },
    {
        "開始時刻・現在",
        "the start time of $A is $B|$B is the start time of $A|$A's start time is $B|$B is $A's start time",
        "the start time of $A is not $B|$B is not the start time of $A|$A's start time is not $B",
        "what is $B the start time of|what is the thing whose start time is $B",
        "what is the start time of $A|what is $A's start time|what is $A in terms of start time",
        "is the start time of $A $B|is $B the start time of $A|is $A's start time $B"
    },
    {
        "開始時刻・過去",
        "the start time of $A was $B|$B was the start time of $A|$A's start time was $B|$B was $A's start time",
        "the start time of $A was not $B|$B was not the start time of $A|$A's start time was not $B",
        "what was $B the start time of|what was the thing whose start time was $B",
        "what was the start time of $A|what was $A's start time|what was $A in terms of start time",
        "was the start time of $A $B|was $B the start time of $A|was $A's start time $B"
    },
    {
        "終了時刻・現在",
        "the end time of $A is $B|$B is the end time of $A|$A's end time is $B|$B is $A's end time",
        "the end time of $A is not $B|$B is not the end time of $A|$A's end time is not $B",
        "what is $B the end time of|what is the thing whose end time is $B",
        "what is the end time of $A|what is $A's end time|what is $A in terms of end time",
        "is the end time of $A $B|is $B the end time of $A|is $A's end time $B"
    },
    {
        "終了時刻・過去",
        "the end time of $A was $B|$B was the end time of $A|$A's end time was $B|$B was $A's end time",
        "the end time of $A was not $B|$B was not the end time of $A|$A's end time was not $B",
        "what was $B the end time of|what was the thing whose end time was $B",
        "what was the end time of $A|what was $A's end time|what was $A in terms of end time",
        "was the end time of $A $B|was $B the end time of $A|was $A's end time $B"
    },
    {
        "出発地・現在",
        "the departure point of $A is $B|$B is the departure point of $A|$A's departure point is $B|$B is $A's departure point",
        "the departure point of $A is not $B|$B is not the departure point of $A|$A's departure point is not $B",
        "what is $B the departure point of|what is the thing whose departure point is $B",
        "what is the departure point of $A|what is $A's departure point|what is $A in terms of departure point",
        "is the departure point of $A $B|is $B the departure point of $A|is $A's departure point $B"
    },
    {
        "出発地・過去",
        "the departure point of $A was $B|$B was the departure point of $A|$A's departure point was $B|$B was $A's departure point",
        "the departure point of $A was not $B|$B was not the departure point of $A|$A's departure point was not $B",
        "what was $B the departure point of|what was the thing whose departure point was $B",
        "what was the departure point of $A|what was $A's departure point|what was $A in terms of departure point",
        "was the departure point of $A $B|was $B the departure point of $A|was $A's departure point $B"
    },
    {
        "目的地・現在",
        "the destination of $A is $B|$B is the destination of $A|$A's destination is $B|$B is $A's destination",
        "the destination of $A is not $B|$B is not the destination of $A|$A's destination is not $B",
        "what is $B the destination of|what is the thing whose destination is $B",
        "what is the destination of $A|what is $A's destination|what is $A in terms of destination",
        "is the destination of $A $B|is $B the destination of $A|is $A's destination $B"
    },
    {
        "目的地・過去",
        "the destination of $A was $B|$B was the destination of $A|$A's destination was $B|$B was $A's destination",
        "the destination of $A was not $B|$B was not the destination of $A|$A's destination was not $B",
        "what was $B the destination of|what was the thing whose destination was $B",
        "what was the destination of $A|what was $A's destination|what was $A in terms of destination",
        "was the destination of $A $B|was $B the destination of $A|was $A's destination $B"
    },
    {
        "経路・現在",
        "the route of $A is $B|$B is the route of $A|$A's route is $B|$B is $A's route",
        "the route of $A is not $B|$B is not the route of $A|$A's route is not $B",
        "what is $B the route of|what is the thing whose route is $B",
        "what is the route of $A|what is $A's route|what is $A in terms of route",
        "is the route of $A $B|is $B the route of $A|is $A's route $B"
    },
    {
        "経路・過去",
        "the route of $A was $B|$B was the route of $A|$A's route was $B|$B was $A's route",
        "the route of $A was not $B|$B was not the route of $A|$A's route was not $B",
        "what was $B the route of|what was the thing whose route was $B",
        "what was the route of $A|what was $A's route|what was $A in terms of route",
        "was the route of $A $B|was $B the route of $A|was $A's route $B"
    },
    {
        "交通手段・現在",
        "the means of transport of $A is $B|$B is the means of transport of $A|$A's means of transport is $B|$B is $A's means of transport",
        "the means of transport of $A is not $B|$B is not the means of transport of $A|$A's means of transport is not $B",
        "what is $B the means of transport of|what is the thing whose means of transport is $B",
        "what is the means of transport of $A|what is $A's means of transport|what is $A in terms of means of transport",
        "is the means of transport of $A $B|is $B the means of transport of $A|is $A's means of transport $B"
    },
    {
        "交通手段・過去",
        "the means of transport of $A was $B|$B was the means of transport of $A|$A's means of transport was $B|$B was $A's means of transport",
        "the means of transport of $A was not $B|$B was not the means of transport of $A|$A's means of transport was not $B",
        "what was $B the means of transport of|what was the thing whose means of transport was $B",
        "what was the means of transport of $A|what was $A's means of transport|what was $A in terms of means of transport",
        "was the means of transport of $A $B|was $B the means of transport of $A|was $A's means of transport $B"
    },
    {
        "会場・現在",
        "the venue of $A is $B|$B is the venue of $A|$A's venue is $B|$B is $A's venue",
        "the venue of $A is not $B|$B is not the venue of $A|$A's venue is not $B",
        "what is $B the venue of|what is the thing whose venue is $B",
        "what is the venue of $A|what is $A's venue|what is $A in terms of venue",
        "is the venue of $A $B|is $B the venue of $A|is $A's venue $B"
    },
    {
        "会場・過去",
        "the venue of $A was $B|$B was the venue of $A|$A's venue was $B|$B was $A's venue",
        "the venue of $A was not $B|$B was not the venue of $A|$A's venue was not $B",
        "what was $B the venue of|what was the thing whose venue was $B",
        "what was the venue of $A|what was $A's venue|what was $A in terms of venue",
        "was the venue of $A $B|was $B the venue of $A|was $A's venue $B"
    },
    {
        "位置・現在",
        "the location of $A is $B|$B is the location of $A|$A's location is $B|$B is $A's location",
        "the location of $A is not $B|$B is not the location of $A|$A's location is not $B",
        "what is $B the location of|what is the thing whose location is $B",
        "what is the location of $A|what is $A's location|what is $A in terms of location",
        "is the location of $A $B|is $B the location of $A|is $A's location $B"
    },
    {
        "位置・過去",
        "the location of $A was $B|$B was the location of $A|$A's location was $B|$B was $A's location",
        "the location of $A was not $B|$B was not the location of $A|$A's location was not $B",
        "what was $B the location of|what was the thing whose location was $B",
        "what was the location of $A|what was $A's location|what was $A in terms of location",
        "was the location of $A $B|was $B the location of $A|was $A's location $B"
    },
    {
        "起源・現在",
        "the origin of $A is $B|$B is the origin of $A|$A's origin is $B|$B is $A's origin",
        "the origin of $A is not $B|$B is not the origin of $A|$A's origin is not $B",
        "what is $B the origin of|what is the thing whose origin is $B",
        "what is the origin of $A|what is $A's origin|what is $A in terms of origin",
        "is the origin of $A $B|is $B the origin of $A|is $A's origin $B"
    },
    {
        "起源・過去",
        "the origin of $A was $B|$B was the origin of $A|$A's origin was $B|$B was $A's origin",
        "the origin of $A was not $B|$B was not the origin of $A|$A's origin was not $B",
        "what was $B the origin of|what was the thing whose origin was $B",
        "what was the origin of $A|what was $A's origin|what was $A in terms of origin",
        "was the origin of $A $B|was $B the origin of $A|was $A's origin $B"
    },
    {
        "用途・現在",
        "the function of $A is $B|$B is the function of $A|$A's function is $B|$B is $A's function",
        "the function of $A is not $B|$B is not the function of $A|$A's function is not $B",
        "what is $B the function of|what is the thing whose function is $B",
        "what is the function of $A|what is $A's function|what is $A in terms of function",
        "is the function of $A $B|is $B the function of $A|is $A's function $B"
    },
    {
        "用途・過去",
        "the function of $A was $B|$B was the function of $A|$A's function was $B|$B was $A's function",
        "the function of $A was not $B|$B was not the function of $A|$A's function was not $B",
        "what was $B the function of|what was the thing whose function was $B",
        "what was the function of $A|what was $A's function|what was $A in terms of function",
        "was the function of $A $B|was $B the function of $A|was $A's function $B"
    },
    {
        "動力源・現在",
        "the power source of $A is $B|$B is the power source of $A|$A's power source is $B|$B is $A's power source",
        "the power source of $A is not $B|$B is not the power source of $A|$A's power source is not $B",
        "what is $B the power source of|what is the thing whose power source is $B",
        "what is the power source of $A|what is $A's power source|what is $A in terms of power source",
        "is the power source of $A $B|is $B the power source of $A|is $A's power source $B"
    },
    {
        "動力源・過去",
        "the power source of $A was $B|$B was the power source of $A|$A's power source was $B|$B was $A's power source",
        "the power source of $A was not $B|$B was not the power source of $A|$A's power source was not $B",
        "what was $B the power source of|what was the thing whose power source was $B",
        "what was the power source of $A|what was $A's power source|what was $A in terms of power source",
        "was the power source of $A $B|was $B the power source of $A|was $A's power source $B"
    },
    {
        "燃料・現在",
        "the fuel of $A is $B|$B is the fuel of $A|$A's fuel is $B|$B is $A's fuel",
        "the fuel of $A is not $B|$B is not the fuel of $A|$A's fuel is not $B",
        "what is $B the fuel of|what is the thing whose fuel is $B",
        "what is the fuel of $A|what is $A's fuel|what is $A in terms of fuel",
        "is the fuel of $A $B|is $B the fuel of $A|is $A's fuel $B"
    },
    {
        "燃料・過去",
        "the fuel of $A was $B|$B was the fuel of $A|$A's fuel was $B|$B was $A's fuel",
        "the fuel of $A was not $B|$B was not the fuel of $A|$A's fuel was not $B",
        "what was $B the fuel of|what was the thing whose fuel was $B",
        "what was the fuel of $A|what was $A's fuel|what was $A in terms of fuel",
        "was the fuel of $A $B|was $B the fuel of $A|was $A's fuel $B"
    },
    {
        "食料・現在",
        "the food source of $A is $B|$B is the food source of $A|$A's food source is $B|$B is $A's food source",
        "the food source of $A is not $B|$B is not the food source of $A|$A's food source is not $B",
        "what is $B the food source of|what is the thing whose food source is $B",
        "what is the food source of $A|what is $A's food source|what is $A in terms of food source",
        "is the food source of $A $B|is $B the food source of $A|is $A's food source $B"
    },
    {
        "食料・過去",
        "the food source of $A was $B|$B was the food source of $A|$A's food source was $B|$B was $A's food source",
        "the food source of $A was not $B|$B was not the food source of $A|$A's food source was not $B",
        "what was $B the food source of|what was the thing whose food source was $B",
        "what was the food source of $A|what was $A's food source|what was $A in terms of food source",
        "was the food source of $A $B|was $B the food source of $A|was $A's food source $B"
    },
    {
        "生息地・現在",
        "the habitat of $A is $B|$B is the habitat of $A|$A's habitat is $B|$B is $A's habitat",
        "the habitat of $A is not $B|$B is not the habitat of $A|$A's habitat is not $B",
        "what is $B the habitat of|what is the thing whose habitat is $B",
        "what is the habitat of $A|what is $A's habitat|what is $A in terms of habitat",
        "is the habitat of $A $B|is $B the habitat of $A|is $A's habitat $B"
    },
    {
        "生息地・過去",
        "the habitat of $A was $B|$B was the habitat of $A|$A's habitat was $B|$B was $A's habitat",
        "the habitat of $A was not $B|$B was not the habitat of $A|$A's habitat was not $B",
        "what was $B the habitat of|what was the thing whose habitat was $B",
        "what was the habitat of $A|what was $A's habitat|what was $A in terms of habitat",
        "was the habitat of $A $B|was $B the habitat of $A|was $A's habitat $B"
    },
    {
        "分布域・現在",
        "the range of $A is $B|$B is the range of $A|$A's range is $B|$B is $A's range",
        "the range of $A is not $B|$B is not the range of $A|$A's range is not $B",
        "what is $B the range of|what is the thing whose range is $B",
        "what is the range of $A|what is $A's range|what is $A in terms of range",
        "is the range of $A $B|is $B the range of $A|is $A's range $B"
    },
    {
        "分布域・過去",
        "the range of $A was $B|$B was the range of $A|$A's range was $B|$B was $A's range",
        "the range of $A was not $B|$B was not the range of $A|$A's range was not $B",
        "what was $B the range of|what was the thing whose range was $B",
        "what was the range of $A|what was $A's range|what was $A in terms of range",
        "was the range of $A $B|was $B the range of $A|was $A's range $B"
    },
    {
        "構成物・現在",
        "the main component of $A is $B|$B is the main component of $A|$A's main component is $B|$B is $A's main component",
        "the main component of $A is not $B|$B is not the main component of $A|$A's main component is not $B",
        "what is $B the main component of|what is the thing whose main component is $B",
        "what is the main component of $A|what is $A's main component|what is $A in terms of main component",
        "is the main component of $A $B|is $B the main component of $A|is $A's main component $B"
    },
    {
        "構成物・過去",
        "the main component of $A was $B|$B was the main component of $A|$A's main component was $B|$B was $A's main component",
        "the main component of $A was not $B|$B was not the main component of $A|$A's main component was not $B",
        "what was $B the main component of|what was the thing whose main component was $B",
        "what was the main component of $A|what was $A's main component|what was $A in terms of main component",
        "was the main component of $A $B|was $B the main component of $A|was $A's main component $B"
    },
    {
        "成分・現在",
        "the main ingredient of $A is $B|$B is the main ingredient of $A|$A's main ingredient is $B|$B is $A's main ingredient",
        "the main ingredient of $A is not $B|$B is not the main ingredient of $A|$A's main ingredient is not $B",
        "what is $B the main ingredient of|what is the thing whose main ingredient is $B",
        "what is the main ingredient of $A|what is $A's main ingredient|what is $A in terms of main ingredient",
        "is the main ingredient of $A $B|is $B the main ingredient of $A|is $A's main ingredient $B"
    },
    {
        "成分・過去",
        "the main ingredient of $A was $B|$B was the main ingredient of $A|$A's main ingredient was $B|$B was $A's main ingredient",
        "the main ingredient of $A was not $B|$B was not the main ingredient of $A|$A's main ingredient was not $B",
        "what was $B the main ingredient of|what was the thing whose main ingredient was $B",
        "what was the main ingredient of $A|what was $A's main ingredient|what was $A in terms of main ingredient",
        "was the main ingredient of $A $B|was $B the main ingredient of $A|was $A's main ingredient $B"
    },
    {
        "副産物・現在",
        "the by-product of $A is $B|$B is the by-product of $A|$A's by-product is $B|$B is $A's by-product",
        "the by-product of $A is not $B|$B is not the by-product of $A|$A's by-product is not $B",
        "what is $B the by-product of|what is the thing whose by-product is $B",
        "what is the by-product of $A|what is $A's by-product|what is $A in terms of by-product",
        "is the by-product of $A $B|is $B the by-product of $A|is $A's by-product $B"
    },
    {
        "副産物・過去",
        "the by-product of $A was $B|$B was the by-product of $A|$A's by-product was $B|$B was $A's by-product",
        "the by-product of $A was not $B|$B was not the by-product of $A|$A's by-product was not $B",
        "what was $B the by-product of|what was the thing whose by-product was $B",
        "what was the by-product of $A|what was $A's by-product|what was $A in terms of by-product",
        "was the by-product of $A $B|was $B the by-product of $A|was $A's by-product $B"
    },
    {
        "記号・現在",
        "the symbol of $A is $B|$B is the symbol of $A|$A's symbol is $B|$B is $A's symbol",
        "the symbol of $A is not $B|$B is not the symbol of $A|$A's symbol is not $B",
        "what is $B the symbol of|what is the thing whose symbol is $B",
        "what is the symbol of $A|what is $A's symbol|what is $A in terms of symbol",
        "is the symbol of $A $B|is $B the symbol of $A|is $A's symbol $B"
    },
    {
        "記号・過去",
        "the symbol of $A was $B|$B was the symbol of $A|$A's symbol was $B|$B was $A's symbol",
        "the symbol of $A was not $B|$B was not the symbol of $A|$A's symbol was not $B",
        "what was $B the symbol of|what was the thing whose symbol was $B",
        "what was the symbol of $A|what was $A's symbol|what was $A in terms of symbol",
        "was the symbol of $A $B|was $B the symbol of $A|was $A's symbol $B"
    },
    {
        "単位・現在",
        "the unit of $A is $B|$B is the unit of $A|$A's unit is $B|$B is $A's unit",
        "the unit of $A is not $B|$B is not the unit of $A|$A's unit is not $B",
        "what is $B the unit of|what is the thing whose unit is $B",
        "what is the unit of $A|what is $A's unit|what is $A in terms of unit",
        "is the unit of $A $B|is $B the unit of $A|is $A's unit $B"
    },
    {
        "単位・過去",
        "the unit of $A was $B|$B was the unit of $A|$A's unit was $B|$B was $A's unit",
        "the unit of $A was not $B|$B was not the unit of $A|$A's unit was not $B",
        "what was $B the unit of|what was the thing whose unit was $B",
        "what was the unit of $A|what was $A's unit|what was $A in terms of unit",
        "was the unit of $A $B|was $B the unit of $A|was $A's unit $B"
    },
    {
        "分類・現在",
        "the classification of $A is $B|$B is the classification of $A|$A's classification is $B|$B is $A's classification",
        "the classification of $A is not $B|$B is not the classification of $A|$A's classification is not $B",
        "what is $B the classification of|what is the thing whose classification is $B",
        "what is the classification of $A|what is $A's classification|what is $A in terms of classification",
        "is the classification of $A $B|is $B the classification of $A|is $A's classification $B"
    },
    {
        "分類・過去",
        "the classification of $A was $B|$B was the classification of $A|$A's classification was $B|$B was $A's classification",
        "the classification of $A was not $B|$B was not the classification of $A|$A's classification was not $B",
        "what was $B the classification of|what was the thing whose classification was $B",
        "what was the classification of $A|what was $A's classification|what was $A in terms of classification",
        "was the classification of $A $B|was $B the classification of $A|was $A's classification $B"
    },
    {
        "識別番号・現在",
        "the identification number of $A is $B|$B is the identification number of $A|$A's identification number is $B|$B is $A's identification number",
        "the identification number of $A is not $B|$B is not the identification number of $A|$A's identification number is not $B",
        "what is $B the identification number of|what is the thing whose identification number is $B",
        "what is the identification number of $A|what is $A's identification number|what is $A in terms of identification number",
        "is the identification number of $A $B|is $B the identification number of $A|is $A's identification number $B"
    },
    {
        "識別番号・過去",
        "the identification number of $A was $B|$B was the identification number of $A|$A's identification number was $B|$B was $A's identification number",
        "the identification number of $A was not $B|$B was not the identification number of $A|$A's identification number was not $B",
        "what was $B the identification number of|what was the thing whose identification number was $B",
        "what was the identification number of $A|what was $A's identification number|what was $A in terms of identification number",
        "was the identification number of $A $B|was $B the identification number of $A|was $A's identification number $B"
    },
};
HC_TABLE(properties4)
