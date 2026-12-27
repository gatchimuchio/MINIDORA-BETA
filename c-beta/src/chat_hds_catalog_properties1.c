/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "正式名称・現在",
        "the official name of $A is $B|$B is the official name of $A|$A's official name is $B|$B is $A's official name",
        "the official name of $A is not $B|$B is not the official name of $A|$A's official name is not $B",
        "what is $B the official name of|what is the thing whose official name is $B",
        "what is the official name of $A|what is $A's official name|what is $A in terms of official name",
        "is the official name of $A $B|is $B the official name of $A|is $A's official name $B"
    },
    {
        "正式名称・過去",
        "the official name of $A was $B|$B was the official name of $A|$A's official name was $B|$B was $A's official name",
        "the official name of $A was not $B|$B was not the official name of $A|$A's official name was not $B",
        "what was $B the official name of|what was the thing whose official name was $B",
        "what was the official name of $A|what was $A's official name|what was $A in terms of official name",
        "was the official name of $A $B|was $B the official name of $A|was $A's official name $B"
    },
    {
        "住所・現在",
        "the address of $A is $B|$B is the address of $A|$A's address is $B|$B is $A's address",
        "the address of $A is not $B|$B is not the address of $A|$A's address is not $B",
        "what is $B the address of|what is the thing whose address is $B",
        "what is the address of $A|what is $A's address|what is $A in terms of address",
        "is the address of $A $B|is $B the address of $A|is $A's address $B"
    },
    {
        "住所・過去",
        "the address of $A was $B|$B was the address of $A|$A's address was $B|$B was $A's address",
        "the address of $A was not $B|$B was not the address of $A|$A's address was not $B",
        "what was $B the address of|what was the thing whose address was $B",
        "what was the address of $A|what was $A's address|what was $A in terms of address",
        "was the address of $A $B|was $B the address of $A|was $A's address $B"
    },
    {
        "所在都市・現在",
        "the home town of $A is $B|$B is the home town of $A|$A's home town is $B|$B is $A's home town",
        "the home town of $A is not $B|$B is not the home town of $A|$A's home town is not $B",
        "what is $B the home town of|what is the thing whose home town is $B",
        "what is the home town of $A|what is $A's home town|what is $A in terms of home town",
        "is the home town of $A $B|is $B the home town of $A|is $A's home town $B"
    },
    {
        "所在都市・過去",
        "the home town of $A was $B|$B was the home town of $A|$A's home town was $B|$B was $A's home town",
        "the home town of $A was not $B|$B was not the home town of $A|$A's home town was not $B",
        "what was $B the home town of|what was the thing whose home town was $B",
        "what was the home town of $A|what was $A's home town|what was $A in terms of home town",
        "was the home town of $A $B|was $B the home town of $A|was $A's home town $B"
    },
    {
        "首都・現在",
        "the capital of $A is $B|$B is the capital of $A|$A's capital is $B|$B is $A's capital",
        "the capital of $A is not $B|$B is not the capital of $A|$A's capital is not $B",
        "what is $B the capital of|what is the thing whose capital is $B",
        "what is the capital of $A|what is $A's capital|what is $A in terms of capital",
        "is the capital of $A $B|is $B the capital of $A|is $A's capital $B"
    },
    {
        "首都・過去",
        "the capital of $A was $B|$B was the capital of $A|$A's capital was $B|$B was $A's capital",
        "the capital of $A was not $B|$B was not the capital of $A|$A's capital was not $B",
        "what was $B the capital of|what was the thing whose capital was $B",
        "what was the capital of $A|what was $A's capital|what was $A in terms of capital",
        "was the capital of $A $B|was $B the capital of $A|was $A's capital $B"
    },
    {
        "中心都市・現在",
        "the main city of $A is $B|$B is the main city of $A|$A's main city is $B|$B is $A's main city",
        "the main city of $A is not $B|$B is not the main city of $A|$A's main city is not $B",
        "what is $B the main city of|what is the thing whose main city is $B",
        "what is the main city of $A|what is $A's main city|what is $A in terms of main city",
        "is the main city of $A $B|is $B the main city of $A|is $A's main city $B"
    },
    {
        "中心都市・過去",
        "the main city of $A was $B|$B was the main city of $A|$A's main city was $B|$B was $A's main city",
        "the main city of $A was not $B|$B was not the main city of $A|$A's main city was not $B",
        "what was $B the main city of|what was the thing whose main city was $B",
        "what was the main city of $A|what was $A's main city|what was $A in terms of main city",
        "was the main city of $A $B|was $B the main city of $A|was $A's main city $B"
    },
    {
        "公用語・現在",
        "the official language of $A is $B|$B is the official language of $A|$A's official language is $B|$B is $A's official language",
        "the official language of $A is not $B|$B is not the official language of $A|$A's official language is not $B",
        "what is $B the official language of|what is the thing whose official language is $B",
        "what is the official language of $A|what is $A's official language|what is $A in terms of official language",
        "is the official language of $A $B|is $B the official language of $A|is $A's official language $B"
    },
    {
        "公用語・過去",
        "the official language of $A was $B|$B was the official language of $A|$A's official language was $B|$B was $A's official language",
        "the official language of $A was not $B|$B was not the official language of $A|$A's official language was not $B",
        "what was $B the official language of|what was the thing whose official language was $B",
        "what was the official language of $A|what was $A's official language|what was $A in terms of official language",
        "was the official language of $A $B|was $B the official language of $A|was $A's official language $B"
    },
    {
        "第一言語・現在",
        "the first language of $A is $B|$B is the first language of $A|$A's first language is $B|$B is $A's first language",
        "the first language of $A is not $B|$B is not the first language of $A|$A's first language is not $B",
        "what is $B the first language of|what is the thing whose first language is $B",
        "what is the first language of $A|what is $A's first language|what is $A in terms of first language",
        "is the first language of $A $B|is $B the first language of $A|is $A's first language $B"
    },
    {
        "第一言語・過去",
        "the first language of $A was $B|$B was the first language of $A|$A's first language was $B|$B was $A's first language",
        "the first language of $A was not $B|$B was not the first language of $A|$A's first language was not $B",
        "what was $B the first language of|what was the thing whose first language was $B",
        "what was the first language of $A|what was $A's first language|what was $A in terms of first language",
        "was the first language of $A $B|was $B the first language of $A|was $A's first language $B"
    },
    {
        "使用通貨・現在",
        "the currency of $A is $B|$B is the currency of $A|$A's currency is $B|$B is $A's currency",
        "the currency of $A is not $B|$B is not the currency of $A|$A's currency is not $B",
        "what is $B the currency of|what is the thing whose currency is $B",
        "what is the currency of $A|what is $A's currency|what is $A in terms of currency",
        "is the currency of $A $B|is $B the currency of $A|is $A's currency $B"
    },
    {
        "使用通貨・過去",
        "the currency of $A was $B|$B was the currency of $A|$A's currency was $B|$B was $A's currency",
        "the currency of $A was not $B|$B was not the currency of $A|$A's currency was not $B",
        "what was $B the currency of|what was the thing whose currency was $B",
        "what was the currency of $A|what was $A's currency|what was $A in terms of currency",
        "was the currency of $A $B|was $B the currency of $A|was $A's currency $B"
    },
    {
        "主食・現在",
        "the staple food of $A is $B|$B is the staple food of $A|$A's staple food is $B|$B is $A's staple food",
        "the staple food of $A is not $B|$B is not the staple food of $A|$A's staple food is not $B",
        "what is $B the staple food of|what is the thing whose staple food is $B",
        "what is the staple food of $A|what is $A's staple food|what is $A in terms of staple food",
        "is the staple food of $A $B|is $B the staple food of $A|is $A's staple food $B"
    },
    {
        "主食・過去",
        "the staple food of $A was $B|$B was the staple food of $A|$A's staple food was $B|$B was $A's staple food",
        "the staple food of $A was not $B|$B was not the staple food of $A|$A's staple food was not $B",
        "what was $B the staple food of|what was the thing whose staple food was $B",
        "what was the staple food of $A|what was $A's staple food|what was $A in terms of staple food",
        "was the staple food of $A $B|was $B the staple food of $A|was $A's staple food $B"
    },
    {
        "信仰・現在",
        "the religion of $A is $B|$B is the religion of $A|$A's religion is $B|$B is $A's religion",
        "the religion of $A is not $B|$B is not the religion of $A|$A's religion is not $B",
        "what is $B the religion of|what is the thing whose religion is $B",
        "what is the religion of $A|what is $A's religion|what is $A in terms of religion",
        "is the religion of $A $B|is $B the religion of $A|is $A's religion $B"
    },
    {
        "信仰・過去",
        "the religion of $A was $B|$B was the religion of $A|$A's religion was $B|$B was $A's religion",
        "the religion of $A was not $B|$B was not the religion of $A|$A's religion was not $B",
        "what was $B the religion of|what was the thing whose religion was $B",
        "what was the religion of $A|what was $A's religion|what was $A in terms of religion",
        "was the religion of $A $B|was $B the religion of $A|was $A's religion $B"
    },
    {
        "主産業・現在",
        "the main industry of $A is $B|$B is the main industry of $A|$A's main industry is $B|$B is $A's main industry",
        "the main industry of $A is not $B|$B is not the main industry of $A|$A's main industry is not $B",
        "what is $B the main industry of|what is the thing whose main industry is $B",
        "what is the main industry of $A|what is $A's main industry|what is $A in terms of main industry",
        "is the main industry of $A $B|is $B the main industry of $A|is $A's main industry $B"
    },
    {
        "主産業・過去",
        "the main industry of $A was $B|$B was the main industry of $A|$A's main industry was $B|$B was $A's main industry",
        "the main industry of $A was not $B|$B was not the main industry of $A|$A's main industry was not $B",
        "what was $B the main industry of|what was the thing whose main industry was $B",
        "what was the main industry of $A|what was $A's main industry|what was $A in terms of main industry",
        "was the main industry of $A $B|was $B the main industry of $A|was $A's main industry $B"
    },
    {
        "主資源・現在",
        "the main resource of $A is $B|$B is the main resource of $A|$A's main resource is $B|$B is $A's main resource",
        "the main resource of $A is not $B|$B is not the main resource of $A|$A's main resource is not $B",
        "what is $B the main resource of|what is the thing whose main resource is $B",
        "what is the main resource of $A|what is $A's main resource|what is $A in terms of main resource",
        "is the main resource of $A $B|is $B the main resource of $A|is $A's main resource $B"
    },
    {
        "主資源・過去",
        "the main resource of $A was $B|$B was the main resource of $A|$A's main resource was $B|$B was $A's main resource",
        "the main resource of $A was not $B|$B was not the main resource of $A|$A's main resource was not $B",
        "what was $B the main resource of|what was the thing whose main resource was $B",
        "what was the main resource of $A|what was $A's main resource|what was $A in terms of main resource",
        "was the main resource of $A $B|was $B the main resource of $A|was $A's main resource $B"
    },
    {
        "主製品・現在",
        "the main product of $A is $B|$B is the main product of $A|$A's main product is $B|$B is $A's main product",
        "the main product of $A is not $B|$B is not the main product of $A|$A's main product is not $B",
        "what is $B the main product of|what is the thing whose main product is $B",
        "what is the main product of $A|what is $A's main product|what is $A in terms of main product",
        "is the main product of $A $B|is $B the main product of $A|is $A's main product $B"
    },
    {
        "主製品・過去",
        "the main product of $A was $B|$B was the main product of $A|$A's main product was $B|$B was $A's main product",
        "the main product of $A was not $B|$B was not the main product of $A|$A's main product was not $B",
        "what was $B the main product of|what was the thing whose main product was $B",
        "what was the main product of $A|what was $A's main product|what was $A in terms of main product",
        "was the main product of $A $B|was $B the main product of $A|was $A's main product $B"
    },
    {
        "主輸出品・現在",
        "the main export of $A is $B|$B is the main export of $A|$A's main export is $B|$B is $A's main export",
        "the main export of $A is not $B|$B is not the main export of $A|$A's main export is not $B",
        "what is $B the main export of|what is the thing whose main export is $B",
        "what is the main export of $A|what is $A's main export|what is $A in terms of main export",
        "is the main export of $A $B|is $B the main export of $A|is $A's main export $B"
    },
    {
        "主輸出品・過去",
        "the main export of $A was $B|$B was the main export of $A|$A's main export was $B|$B was $A's main export",
        "the main export of $A was not $B|$B was not the main export of $A|$A's main export was not $B",
        "what was $B the main export of|what was the thing whose main export was $B",
        "what was the main export of $A|what was $A's main export|what was $A in terms of main export",
        "was the main export of $A $B|was $B the main export of $A|was $A's main export $B"
    },
    {
        "主輸入品・現在",
        "the main import of $A is $B|$B is the main import of $A|$A's main import is $B|$B is $A's main import",
        "the main import of $A is not $B|$B is not the main import of $A|$A's main import is not $B",
        "what is $B the main import of|what is the thing whose main import is $B",
        "what is the main import of $A|what is $A's main import|what is $A in terms of main import",
        "is the main import of $A $B|is $B the main import of $A|is $A's main import $B"
    },
    {
        "主輸入品・過去",
        "the main import of $A was $B|$B was the main import of $A|$A's main import was $B|$B was $A's main import",
        "the main import of $A was not $B|$B was not the main import of $A|$A's main import was not $B",
        "what was $B the main import of|what was the thing whose main import was $B",
        "what was the main import of $A|what was $A's main import|what was $A in terms of main import",
        "was the main import of $A $B|was $B the main import of $A|was $A's main import $B"
    },
    {
        "国籍・現在",
        "the nationality of $A is $B|$B is the nationality of $A|$A's nationality is $B|$B is $A's nationality",
        "the nationality of $A is not $B|$B is not the nationality of $A|$A's nationality is not $B",
        "what is $B the nationality of|what is the thing whose nationality is $B",
        "what is the nationality of $A|what is $A's nationality|what is $A in terms of nationality",
        "is the nationality of $A $B|is $B the nationality of $A|is $A's nationality $B"
    },
    {
        "国籍・過去",
        "the nationality of $A was $B|$B was the nationality of $A|$A's nationality was $B|$B was $A's nationality",
        "the nationality of $A was not $B|$B was not the nationality of $A|$A's nationality was not $B",
        "what was $B the nationality of|what was the thing whose nationality was $B",
        "what was the nationality of $A|what was $A's nationality|what was $A in terms of nationality",
        "was the nationality of $A $B|was $B the nationality of $A|was $A's nationality $B"
    },
    {
        "出生地・現在",
        "the birthplace of $A is $B|$B is the birthplace of $A|$A's birthplace is $B|$B is $A's birthplace",
        "the birthplace of $A is not $B|$B is not the birthplace of $A|$A's birthplace is not $B",
        "what is $B the birthplace of|what is the thing whose birthplace is $B",
        "what is the birthplace of $A|what is $A's birthplace|what is $A in terms of birthplace",
        "is the birthplace of $A $B|is $B the birthplace of $A|is $A's birthplace $B"
    },
    {
        "出生地・過去",
        "the birthplace of $A was $B|$B was the birthplace of $A|$A's birthplace was $B|$B was $A's birthplace",
        "the birthplace of $A was not $B|$B was not the birthplace of $A|$A's birthplace was not $B",
        "what was $B the birthplace of|what was the thing whose birthplace was $B",
        "what was the birthplace of $A|what was $A's birthplace|what was $A in terms of birthplace",
        "was the birthplace of $A $B|was $B the birthplace of $A|was $A's birthplace $B"
    },
    {
        "出身地・現在",
        "the place of origin of $A is $B|$B is the place of origin of $A|$A's place of origin is $B|$B is $A's place of origin",
        "the place of origin of $A is not $B|$B is not the place of origin of $A|$A's place of origin is not $B",
        "what is $B the place of origin of|what is the thing whose place of origin is $B",
        "what is the place of origin of $A|what is $A's place of origin|what is $A in terms of place of origin",
        "is the place of origin of $A $B|is $B the place of origin of $A|is $A's place of origin $B"
    },
    {
        "出身地・過去",
        "the place of origin of $A was $B|$B was the place of origin of $A|$A's place of origin was $B|$B was $A's place of origin",
        "the place of origin of $A was not $B|$B was not the place of origin of $A|$A's place of origin was not $B",
        "what was $B the place of origin of|what was the thing whose place of origin was $B",
        "what was the place of origin of $A|what was $A's place of origin|what was $A in terms of place of origin",
        "was the place of origin of $A $B|was $B the place of origin of $A|was $A's place of origin $B"
    },
    {
        "職業・現在",
        "the occupation of $A is $B|$B is the occupation of $A|$A's occupation is $B|$B is $A's occupation",
        "the occupation of $A is not $B|$B is not the occupation of $A|$A's occupation is not $B",
        "what is $B the occupation of|what is the thing whose occupation is $B",
        "what is the occupation of $A|what is $A's occupation|what is $A in terms of occupation",
        "is the occupation of $A $B|is $B the occupation of $A|is $A's occupation $B"
    },
    {
        "職業・過去",
        "the occupation of $A was $B|$B was the occupation of $A|$A's occupation was $B|$B was $A's occupation",
        "the occupation of $A was not $B|$B was not the occupation of $A|$A's occupation was not $B",
        "what was $B the occupation of|what was the thing whose occupation was $B",
        "what was the occupation of $A|what was $A's occupation|what was $A in terms of occupation",
        "was the occupation of $A $B|was $B the occupation of $A|was $A's occupation $B"
    },
    {
        "専門分野・現在",
        "the specialty of $A is $B|$B is the specialty of $A|$A's specialty is $B|$B is $A's specialty",
        "the specialty of $A is not $B|$B is not the specialty of $A|$A's specialty is not $B",
        "what is $B the specialty of|what is the thing whose specialty is $B",
        "what is the specialty of $A|what is $A's specialty|what is $A in terms of specialty",
        "is the specialty of $A $B|is $B the specialty of $A|is $A's specialty $B"
    },
    {
        "専門分野・過去",
        "the specialty of $A was $B|$B was the specialty of $A|$A's specialty was $B|$B was $A's specialty",
        "the specialty of $A was not $B|$B was not the specialty of $A|$A's specialty was not $B",
        "what was $B the specialty of|what was the thing whose specialty was $B",
        "what was the specialty of $A|what was $A's specialty|what was $A in terms of specialty",
        "was the specialty of $A $B|was $B the specialty of $A|was $A's specialty $B"
    },
    {
        "専門領域・現在",
        "the field of expertise of $A is $B|$B is the field of expertise of $A|$A's field of expertise is $B|$B is $A's field of expertise",
        "the field of expertise of $A is not $B|$B is not the field of expertise of $A|$A's field of expertise is not $B",
        "what is $B the field of expertise of|what is the thing whose field of expertise is $B",
        "what is the field of expertise of $A|what is $A's field of expertise|what is $A in terms of field of expertise",
        "is the field of expertise of $A $B|is $B the field of expertise of $A|is $A's field of expertise $B"
    },
    {
        "専門領域・過去",
        "the field of expertise of $A was $B|$B was the field of expertise of $A|$A's field of expertise was $B|$B was $A's field of expertise",
        "the field of expertise of $A was not $B|$B was not the field of expertise of $A|$A's field of expertise was not $B",
        "what was $B the field of expertise of|what was the thing whose field of expertise was $B",
        "what was the field of expertise of $A|what was $A's field of expertise|what was $A in terms of field of expertise",
        "was the field of expertise of $A $B|was $B the field of expertise of $A|was $A's field of expertise $B"
    },
    {
        "研究分野・現在",
        "the field of study of $A is $B|$B is the field of study of $A|$A's field of study is $B|$B is $A's field of study",
        "the field of study of $A is not $B|$B is not the field of study of $A|$A's field of study is not $B",
        "what is $B the field of study of|what is the thing whose field of study is $B",
        "what is the field of study of $A|what is $A's field of study|what is $A in terms of field of study",
        "is the field of study of $A $B|is $B the field of study of $A|is $A's field of study $B"
    },
    {
        "研究分野・過去",
        "the field of study of $A was $B|$B was the field of study of $A|$A's field of study was $B|$B was $A's field of study",
        "the field of study of $A was not $B|$B was not the field of study of $A|$A's field of study was not $B",
        "what was $B the field of study of|what was the thing whose field of study was $B",
        "what was the field of study of $A|what was $A's field of study|what was $A in terms of field of study",
        "was the field of study of $A $B|was $B the field of study of $A|was $A's field of study $B"
    },
    {
        "勤務先・現在",
        "the employer of $A is $B|$B is the employer of $A|$A's employer is $B|$B is $A's employer",
        "the employer of $A is not $B|$B is not the employer of $A|$A's employer is not $B",
        "what is $B the employer of|what is the thing whose employer is $B",
        "who is the employer of $A|who is $A's employer|who is $A in terms of employer",
        "is the employer of $A $B|is $B the employer of $A|is $A's employer $B"
    },
    {
        "勤務先・過去",
        "the employer of $A was $B|$B was the employer of $A|$A's employer was $B|$B was $A's employer",
        "the employer of $A was not $B|$B was not the employer of $A|$A's employer was not $B",
        "what was $B the employer of|what was the thing whose employer was $B",
        "who was the employer of $A|who was $A's employer|who was $A in terms of employer",
        "was the employer of $A $B|was $B the employer of $A|was $A's employer $B"
    },
    {
        "役職・現在",
        "the job title of $A is $B|$B is the job title of $A|$A's job title is $B|$B is $A's job title",
        "the job title of $A is not $B|$B is not the job title of $A|$A's job title is not $B",
        "what is $B the job title of|what is the thing whose job title is $B",
        "what is the job title of $A|what is $A's job title|what is $A in terms of job title",
        "is the job title of $A $B|is $B the job title of $A|is $A's job title $B"
    },
    {
        "役職・過去",
        "the job title of $A was $B|$B was the job title of $A|$A's job title was $B|$B was $A's job title",
        "the job title of $A was not $B|$B was not the job title of $A|$A's job title was not $B",
        "what was $B the job title of|what was the thing whose job title was $B",
        "what was the job title of $A|what was $A's job title|what was $A in terms of job title",
        "was the job title of $A $B|was $B the job title of $A|was $A's job title $B"
    },
    {
        "指導者・現在",
        "the leader of $A is $B|$B is the leader of $A|$A's leader is $B|$B is $A's leader",
        "the leader of $A is not $B|$B is not the leader of $A|$A's leader is not $B",
        "what is $B the leader of|what is the thing whose leader is $B",
        "who is the leader of $A|who is $A's leader|who is $A in terms of leader",
        "is the leader of $A $B|is $B the leader of $A|is $A's leader $B"
    },
    {
        "指導者・過去",
        "the leader of $A was $B|$B was the leader of $A|$A's leader was $B|$B was $A's leader",
        "the leader of $A was not $B|$B was not the leader of $A|$A's leader was not $B",
        "what was $B the leader of|what was the thing whose leader was $B",
        "who was the leader of $A|who was $A's leader|who was $A in terms of leader",
        "was the leader of $A $B|was $B the leader of $A|was $A's leader $B"
    },
    {
        "指導教員・現在",
        "the advisor of $A is $B|$B is the advisor of $A|$A's advisor is $B|$B is $A's advisor",
        "the advisor of $A is not $B|$B is not the advisor of $A|$A's advisor is not $B",
        "what is $B the advisor of|what is the thing whose advisor is $B",
        "who is the advisor of $A|who is $A's advisor|who is $A in terms of advisor",
        "is the advisor of $A $B|is $B the advisor of $A|is $A's advisor $B"
    },
    {
        "指導教員・過去",
        "the advisor of $A was $B|$B was the advisor of $A|$A's advisor was $B|$B was $A's advisor",
        "the advisor of $A was not $B|$B was not the advisor of $A|$A's advisor was not $B",
        "what was $B the advisor of|what was the thing whose advisor was $B",
        "who was the advisor of $A|who was $A's advisor|who was $A in terms of advisor",
        "was the advisor of $A $B|was $B the advisor of $A|was $A's advisor $B"
    },
};
HC_TABLE(properties1)
