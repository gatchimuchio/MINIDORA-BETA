/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
/* An operation is recognized only when the entire command, apart from
 * explicit operands, denotes a member of this grammar. Quoted source
 * material is never searched for an instruction. */
typedef struct {UgOperation op;UgUnit unit;UgLocale l;bool descending;const char *aliases;} Command;
static const Command commands[]={
 {UG_PAIR_ADD,UG_UNIT_LIST,UG_EN,false,"add the vectors element by element|calculate the elementwise sum"},
 {UG_PAIR_ADD,UG_UNIT_LIST,UG_FR,false,"additionnez les vecteurs terme à terme"},
 {UG_PAIR_ADD,UG_UNIT_LIST,UG_ES,false,"suma los vectores elemento a elemento"},
 {UG_PAIR_ADD,UG_UNIT_LIST,UG_ZH,false,"两个向量逐项相加"},
 {UG_PAIR_ADD,UG_UNIT_LIST,UG_JA,false,"ベクトルを要素ごとに加算して"},
 {UG_PAIR_SUB,UG_UNIT_LIST,UG_EN,false,"subtract the second vector from the first element by element|calculate the elementwise difference"},
 {UG_PAIR_SUB,UG_UNIT_LIST,UG_FR,false,"soustrayez les vecteurs terme à terme"},
 {UG_PAIR_SUB,UG_UNIT_LIST,UG_ES,false,"resta los vectores elemento a elemento"},
 {UG_PAIR_SUB,UG_UNIT_LIST,UG_ZH,false,"两个向量逐项相减"},
 {UG_PAIR_SUB,UG_UNIT_LIST,UG_JA,false,"ベクトルを要素ごとに減算して"},
 {UG_PAIR_MUL,UG_UNIT_LIST,UG_EN,false,"multiply the vectors element by element|calculate the elementwise product"},
 {UG_PAIR_MUL,UG_UNIT_LIST,UG_FR,false,"multipliez les vecteurs terme à terme"},
 {UG_PAIR_MUL,UG_UNIT_LIST,UG_ES,false,"multiplica los vectores elemento a elemento"},
 {UG_PAIR_MUL,UG_UNIT_LIST,UG_ZH,false,"两个向量逐项相乘"},
 {UG_PAIR_MUL,UG_UNIT_LIST,UG_JA,false,"ベクトルを要素ごとに乗算して"},
 {UG_PAIR_DIV,UG_UNIT_LIST,UG_EN,false,"divide the first vector by the second element by element|calculate the elementwise quotient"},
 {UG_PAIR_DIV,UG_UNIT_LIST,UG_FR,false,"divisez les vecteurs terme à terme"},
 {UG_PAIR_DIV,UG_UNIT_LIST,UG_ES,false,"divide los vectores elemento a elemento"},
 {UG_PAIR_DIV,UG_UNIT_LIST,UG_ZH,false,"两个向量逐项相除"},
 {UG_PAIR_DIV,UG_UNIT_LIST,UG_JA,false,"ベクトルを要素ごとに除算して"},
 {UG_PAIR_MIN,UG_UNIT_LIST,UG_EN,false,"calculate the elementwise minimum"},
 {UG_PAIR_MIN,UG_UNIT_LIST,UG_FR,false,"calculez le minimum terme à terme"},
 {UG_PAIR_MIN,UG_UNIT_LIST,UG_ES,false,"calcula el mínimo elemento a elemento"},
 {UG_PAIR_MIN,UG_UNIT_LIST,UG_ZH,false,"求逐项最小值"},
 {UG_PAIR_MIN,UG_UNIT_LIST,UG_JA,false,"要素ごとの最小値を求めて"},
 {UG_PAIR_MAX,UG_UNIT_LIST,UG_EN,false,"calculate the elementwise maximum"},
 {UG_PAIR_MAX,UG_UNIT_LIST,UG_FR,false,"calculez le maximum terme à terme"},
 {UG_PAIR_MAX,UG_UNIT_LIST,UG_ES,false,"calcula el máximo elemento a elemento"},
 {UG_PAIR_MAX,UG_UNIT_LIST,UG_ZH,false,"求逐项最大值"},
 {UG_PAIR_MAX,UG_UNIT_LIST,UG_JA,false,"要素ごとの最大値を求めて"},
 {UG_PAIR_DOT,UG_UNIT_LIST,UG_EN,false,"calculate the dot product|find the scalar product"},
 {UG_PAIR_DOT,UG_UNIT_LIST,UG_FR,false,"calculez le produit scalaire"},
 {UG_PAIR_DOT,UG_UNIT_LIST,UG_ES,false,"calcula el producto escalar"},
 {UG_PAIR_DOT,UG_UNIT_LIST,UG_ZH,false,"计算向量点积"},
 {UG_PAIR_DOT,UG_UNIT_LIST,UG_JA,false,"内積を求めて"},
 {UG_PAIR_MANHATTAN,UG_UNIT_LIST,UG_EN,false,"calculate the manhattan distance"},
 {UG_PAIR_MANHATTAN,UG_UNIT_LIST,UG_FR,false,"calculez la distance de Manhattan"},
 {UG_PAIR_MANHATTAN,UG_UNIT_LIST,UG_ES,false,"calcula la distancia de Manhattan"},
 {UG_PAIR_MANHATTAN,UG_UNIT_LIST,UG_ZH,false,"计算曼哈顿距离"},
 {UG_PAIR_MANHATTAN,UG_UNIT_LIST,UG_JA,false,"マンハッタン距離を求めて"},
 {UG_PAIR_EUCLIDEAN,UG_UNIT_LIST,UG_EN,false,"calculate the euclidean distance"},
 {UG_PAIR_EUCLIDEAN,UG_UNIT_LIST,UG_FR,false,"calculez la distance euclidienne"},
 {UG_PAIR_EUCLIDEAN,UG_UNIT_LIST,UG_ES,false,"calcula la distancia euclidiana"},
 {UG_PAIR_EUCLIDEAN,UG_UNIT_LIST,UG_ZH,false,"计算欧氏距离"},
 {UG_PAIR_EUCLIDEAN,UG_UNIT_LIST,UG_JA,false,"ユークリッド距離を求めて"},
 {UG_PAIR_COV_POP,UG_UNIT_LIST,UG_EN,false,"calculate the population covariance"},
 {UG_PAIR_COV_POP,UG_UNIT_LIST,UG_FR,false,"calculez la covariance de population"},
 {UG_PAIR_COV_POP,UG_UNIT_LIST,UG_ES,false,"calcula la covarianza poblacional"},
 {UG_PAIR_COV_POP,UG_UNIT_LIST,UG_ZH,false,"计算总体协方差"},
 {UG_PAIR_COV_POP,UG_UNIT_LIST,UG_JA,false,"母共分散を求めて"},
 {UG_PAIR_COV_SAMPLE,UG_UNIT_LIST,UG_EN,false,"calculate the sample covariance"},
 {UG_PAIR_COV_SAMPLE,UG_UNIT_LIST,UG_FR,false,"calculez la covariance d’échantillon"},
 {UG_PAIR_COV_SAMPLE,UG_UNIT_LIST,UG_ES,false,"calcula la covarianza muestral"},
 {UG_PAIR_COV_SAMPLE,UG_UNIT_LIST,UG_ZH,false,"计算样本协方差"},
 {UG_PAIR_COV_SAMPLE,UG_UNIT_LIST,UG_JA,false,"標本共分散を求めて"},
 {UG_PAIR_CORRELATION,UG_UNIT_LIST,UG_EN,false,"calculate the pearson correlation"},
 {UG_PAIR_CORRELATION,UG_UNIT_LIST,UG_FR,false,"calculez la corrélation de Pearson"},
 {UG_PAIR_CORRELATION,UG_UNIT_LIST,UG_ES,false,"calcula la correlación de Pearson"},
 {UG_PAIR_CORRELATION,UG_UNIT_LIST,UG_ZH,false,"计算皮尔逊相关系数"},
 {UG_PAIR_CORRELATION,UG_UNIT_LIST,UG_JA,false,"ピアソン相関を求めて"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_EN,false,"calculate the set union|find the union of the two lists"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_FR,false,"calculez l’union"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_ES,false,"calcula la unión"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_PT,false,"calcule a união"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_IT,false,"calcola l’unione"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_RU,false,"найди объединение"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_ZH,false,"求两个集合的并集"},
 {UG_SET_UNION,UG_UNIT_LIST,UG_JA,false,"集合の和を求めて"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_EN,false,"calculate the set intersection|find the intersection of the two lists"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_FR,false,"calculez l’intersection"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_ES,false,"calcula la intersección"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_PT,false,"calcule a interseção"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_IT,false,"calcola l’intersezione"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_RU,false,"найди пересечение"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_ZH,false,"求两个集合的交集"},
 {UG_SET_INTERSECTION,UG_UNIT_LIST,UG_JA,false,"集合の積を求めて"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_EN,false,"calculate the set difference|find the items in the first set but not the second"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_FR,false,"calculez la différence des ensembles"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_ES,false,"calcula la diferencia de conjuntos"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_PT,false,"calcule a diferença dos conjuntos"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_IT,false,"calcola la differenza degli insiemi"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_RU,false,"найди разность множеств"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_ZH,false,"求两个集合的差集"},
 {UG_SET_DIFFERENCE,UG_UNIT_LIST,UG_JA,false,"集合の差を求めて"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_EN,false,"calculate the symmetric difference"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_FR,false,"calculez la différence symétrique"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_ES,false,"calcula la diferencia simétrica"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_PT,false,"calcule a diferença simétrica"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_IT,false,"calcola la differenza simmetrica"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_RU,false,"найди симметрическую разность"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_ZH,false,"求两个集合的对称差"},
 {UG_SET_SYMMETRIC,UG_UNIT_LIST,UG_JA,false,"集合の対称差を求めて"},
 {UG_BAG_UNION,UG_UNIT_LIST,UG_EN,false,"calculate the multiset union"},
 {UG_BAG_INTERSECTION,UG_UNIT_LIST,UG_EN,false,"calculate the multiset intersection"},
 {UG_BAG_DIFFERENCE,UG_UNIT_LIST,UG_EN,false,"calculate the multiset difference"},
 {UG_BAG_SUM,UG_UNIT_LIST,UG_EN,false,"calculate the multiset sum"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_EN,false,"is the first set a subset of the second|check set inclusion"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_FR,false,"le premier ensemble est-il inclus dans le second"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_ES,false,"es el primer conjunto un subconjunto del segundo"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_PT,false,"o primeiro conjunto é subconjunto do segundo"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_IT,false,"il primo insieme è un sottoinsieme del secondo"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_RU,false,"является ли первое множество подмножеством второго"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_ZH,false,"第一个集合是第二个集合的子集吗"},
 {UG_SET_SUBSET,UG_UNIT_LIST,UG_JA,false,"第一集合は第二集合の部分集合か"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_EN,false,"are the two sets equal|check set equality"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_FR,false,"les deux ensembles sont-ils égaux"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_ES,false,"son iguales los dos conjuntos"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_PT,false,"os dois conjuntos são iguais"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_IT,false,"i due insiemi sono uguali"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_RU,false,"равны ли два множества"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_ZH,false,"两个集合相等吗"},
 {UG_SET_EQUAL,UG_UNIT_LIST,UG_JA,false,"二つの集合は等しいか"},
 {UG_SET_DISJOINT,UG_UNIT_LIST,UG_EN,false,"are the two sets disjoint|check set disjointness"},
 {UG_BAG_SUBSET,UG_UNIT_LIST,UG_EN,false,"is the first multiset a subset of the second"},
 {UG_BAG_EQUAL,UG_UNIT_LIST,UG_EN,false,"are the two multisets equal"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_EN,false,"sum the numbers|calculate the sum|sum the values"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_FR,false,"calculez la somme"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_ES,false,"calcula la suma"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_PT,false,"calcule a soma"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_IT,false,"calcola la somma"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_RU,false,"вычисли сумму"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_HI,false,"संख्याओं का योग निकालें"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_ZH,false,"计算总和"},
 {UG_AGG_SUM,UG_UNIT_LIST,UG_JA,false,"数値の合計を求めて"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_EN,false,"calculate the arithmetic mean|calculate the mean|average the numbers"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_FR,false,"calculez la moyenne"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_ES,false,"calcula la media"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_PT,false,"calcule a média"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_IT,false,"calcola la media"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_RU,false,"вычисли среднее"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_HI,false,"संख्याओं का औसत निकालें"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_ZH,false,"计算平均值"},
 {UG_AGG_MEAN,UG_UNIT_LIST,UG_JA,false,"数値の平均を求めて"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_EN,false,"find the smallest number|find the minimum value"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_FR,false,"trouvez le minimum"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_ES,false,"encuentra el mínimo"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_PT,false,"encontre o mínimo"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_IT,false,"trova il minimo"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_RU,false,"найди минимум"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_HI,false,"न्यूनतम संख्या खोजें"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_ZH,false,"求最小值"},
 {UG_AGG_MIN,UG_UNIT_LIST,UG_JA,false,"数値の最小値を求めて"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_EN,false,"find the largest number|find the maximum value"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_FR,false,"trouvez le maximum"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_ES,false,"encuentra el máximo"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_PT,false,"encontre o máximo"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_IT,false,"trova il massimo"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_RU,false,"найди максимум"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_HI,false,"अधिकतम संख्या खोजें"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_ZH,false,"求最大值"},
 {UG_AGG_MAX,UG_UNIT_LIST,UG_JA,false,"数値の最大値を求めて"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_EN,false,"calculate the median"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_FR,false,"calculez la médiane"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_ES,false,"calcula la mediana"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_PT,false,"calcule a mediana"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_IT,false,"calcola la mediana"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_RU,false,"вычисли медиану"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_HI,false,"माध्यिका निकालें"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_ZH,false,"计算中位数"},
 {UG_AGG_MEDIAN,UG_UNIT_LIST,UG_JA,false,"数値の中央値を求めて"},
 {UG_AGG_RANGE,UG_UNIT_LIST,UG_EN,false,"calculate the numeric range|subtract the minimum from the maximum"},
 {UG_AGG_POPVAR,UG_UNIT_LIST,UG_EN,false,"calculate the population variance"},
 {UG_AGG_SAMPLEVAR,UG_UNIT_LIST,UG_EN,false,"calculate the sample variance"},
 {UG_AGG_POPSD,UG_UNIT_LIST,UG_EN,false,"calculate the population standard deviation"},
 {UG_AGG_SAMPLESD,UG_UNIT_LIST,UG_EN,false,"calculate the sample standard deviation"},
 {UG_MAP_LENGTH,UG_UNIT_LIST,UG_EN,false,"map each item to its character count|replace each item with its length"},
 {UG_MAP_CUMSUM,UG_UNIT_LIST,UG_EN,false,"calculate cumulative sums|calculate the running totals"},
 {UG_MAP_DIFF,UG_UNIT_LIST,UG_EN,false,"calculate consecutive differences|subtract each previous value from the next"},
 {UG_MAP_ABS,UG_UNIT_LIST,UG_EN,false,"take the absolute value of each number|map numbers to their absolute values"},
 {UG_MAP_FREQ,UG_UNIT_LIST,UG_EN,false,"replace each item with its occurrence count|map each item to its frequency"},
 {UG_ONCE,UG_UNIT_LIST,UG_EN,false,"keep items occurring exactly once|keep items appearing only once"},
 {UG_REPEATED,UG_UNIT_LIST,UG_EN,false,"list repeated items once|keep distinct repeated items"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_EN,false,"sort numerically|sort numbers in ascending order|sort from smallest to largest|sort the numbers"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_EN,true,"sort numerically descending|sort numbers in descending order|sort from largest to smallest"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_FR,false,"triez par valeur numérique|trier les nombres par ordre croissant"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_ES,false,"ordena numéricamente|ordena los números de menor a mayor"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_PT,false,"ordene numericamente|ordene os números em ordem crescente"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_IT,false,"ordina numericamente|ordina i numeri in ordine crescente"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_RU,false,"отсортируй числа по возрастанию"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_HI,false,"संख्याओं को आरोही क्रम में लगाएँ"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_ZH,false,"按数值升序排列|按数字大小排序"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_JA,false,"数値の昇順に並べ替えて|数値順に整列"},
 {UG_SORT_NUMERIC,UG_UNIT_LIST,UG_JA,true,"数値の降順に並べ替えて"},
 {UG_SORT,UG_UNIT_LIST,UG_EN,false,"sort|sort alphabetically|sort the list|sort the list alphabetically|alphabetize|alphabetize the following|sort these items alphabetically|arrange alphabetically"},
 {UG_SORT,UG_UNIT_LIST,UG_EN,true,"sort in reverse alphabetical order|sort alphabetically descending|sort descending|sort the list in descending order"},
 {UG_REVERSE,UG_UNIT_LIST,UG_EN,false,"reverse|reverse the list|reverse the order|reverse the items|reverse these items|reverse the order of the following items"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_EN,false,"deduplicate|remove duplicates|remove duplicates from the list|remove duplicate items|list each item once"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_EN,false,"sort by length|sort by increasing length|sort the items by length|sort from shortest to longest"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_EN,true,"sort by decreasing length|sort from longest to shortest"},
 {UG_COUNT,UG_UNIT_LIST,UG_EN,false,"count items|count the items|count the elements|how many items are there"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_EN,false,"number the items|number the list|make a numbered list|convert to a numbered list"},
 {UG_BULLETS,UG_UNIT_LIST,UG_EN,false,"make a bulleted list|convert to bullet points|make bullet points|put these items into bullet points"},
 {UG_CSV,UG_UNIT_LIST,UG_EN,false,"convert to csv|convert the list to csv|make a comma-separated list|write as a comma separated list"},
 {UG_JSON,UG_UNIT_LIST,UG_EN,false,"convert to a json array|convert the list to a json array|format as a json array|make a json array"},
 {UG_MARKDOWN,UG_UNIT_LINE,UG_EN,false,"convert csv to a markdown table|convert tsv to a markdown table|make a markdown table from csv|convert to a markdown table"},
 {UG_UPPER,UG_UNIT_LIST,UG_EN,false,"uppercase|make uppercase|convert to uppercase|write in uppercase|convert the following to uppercase|capitalize all letters"},
 {UG_LOWER,UG_UNIT_LIST,UG_EN,false,"lowercase|make lowercase|convert to lowercase|write in lowercase|convert the following to lowercase"},
 {UG_TRIM,UG_UNIT_LIST,UG_EN,false,"trim whitespace|normalize whitespace|collapse whitespace"},
 {UG_REVERSE,UG_UNIT_WORD,UG_EN,false,"reverse the words|reverse word order|reverse the order of words"},
 {UG_REVERSE,UG_UNIT_SENTENCE,UG_EN,false,"reverse the sentences|reverse sentence order|reverse the order of sentences"},
 {UG_REVERSE,UG_UNIT_LINE,UG_EN,false,"reverse the lines|reverse line order|reverse the order of lines"},
 {UG_REVERSE,UG_UNIT_PARAGRAPH,UG_EN,false,"reverse the paragraphs|reverse paragraph order"},
 {UG_COUNT,UG_UNIT_WORD,UG_EN,false,"count words|count the words|count the words in this text"},
 {UG_COUNT,UG_UNIT_SENTENCE,UG_EN,false,"count sentences|count the sentences|count the sentences in this text"},
 {UG_COUNT,UG_UNIT_LINE,UG_EN,false,"count lines|count the lines"},
 {UG_COUNT,UG_UNIT_PARAGRAPH,UG_EN,false,"count paragraphs|count the paragraphs"},
 {UG_UNIQUE,UG_UNIT_LINE,UG_EN,false,"remove duplicate lines|deduplicate lines"},
 {UG_UNIQUE,UG_UNIT_WORD,UG_EN,false,"remove duplicate words|deduplicate words"},
 {UG_ACROSTIC,UG_UNIT_LINE,UG_EN,false,"take the first letter of each line|extract the first letter of every line|read the initials of the lines"},
 {UG_ACROSTIC,UG_UNIT_WORD,UG_EN,false,"take the first letter of each word|extract the initials|extract the first letter of each word"},
 {UG_INTERLEAVE,UG_UNIT_LIST,UG_EN,false,"interleave the two lists|alternate the two lists"},
 {UG_SORT,UG_UNIT_LIST,UG_FR,false,"trier|triez|triez par ordre alphabétique|classez par ordre alphabétique|trier les éléments"},
 {UG_SORT,UG_UNIT_LIST,UG_FR,true,"triez par ordre alphabétique inverse|trier par ordre décroissant"},
 {UG_REVERSE,UG_UNIT_LIST,UG_FR,false,"inversez la liste|inverser la liste|inversez l'ordre|inversez les éléments"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_FR,false,"supprimez les doublons|supprimer les doublons|éliminez les doublons"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_FR,false,"triez par longueur|trier par longueur"},
 {UG_COUNT,UG_UNIT_LIST,UG_FR,false,"comptez les éléments|compter les éléments"},
 {UG_COUNT,UG_UNIT_WORD,UG_FR,false,"comptez les mots|compter les mots"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_FR,false,"numérotez les éléments|numéroter la liste"},
 {UG_BULLETS,UG_UNIT_LIST,UG_FR,false,"faites une liste à puces|convertissez en liste à puces"},
 {UG_UPPER,UG_UNIT_LIST,UG_FR,false,"mettez en majuscules|convertissez en majuscules"},
 {UG_LOWER,UG_UNIT_LIST,UG_FR,false,"mettez en minuscules|convertissez en minuscules"},
 {UG_JSON,UG_UNIT_LIST,UG_FR,false,"convertissez en tableau json|convertir en tableau json"},
 {UG_SORT,UG_UNIT_LIST,UG_ES,false,"ordena alfabéticamente|ordenar alfabéticamente|ordene alfabéticamente"},
 {UG_SORT,UG_UNIT_LIST,UG_ES,true,"ordena en orden alfabético inverso|ordene en orden descendente"},
 {UG_REVERSE,UG_UNIT_LIST,UG_ES,false,"invierte la lista|invertir la lista|invierte el orden"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_ES,false,"elimina duplicados|eliminar duplicados|elimina los duplicados"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_ES,false,"ordena por longitud|ordenar por longitud"},
 {UG_COUNT,UG_UNIT_LIST,UG_ES,false,"cuenta los elementos|contar los elementos"},
 {UG_COUNT,UG_UNIT_WORD,UG_ES,false,"cuenta las palabras|contar palabras"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_ES,false,"numera los elementos|numerar la lista"},
 {UG_BULLETS,UG_UNIT_LIST,UG_ES,false,"haz una lista con viñetas|convierte en una lista con viñetas"},
 {UG_UPPER,UG_UNIT_LIST,UG_ES,false,"convierte a mayúsculas|convierte en mayúsculas"},
 {UG_LOWER,UG_UNIT_LIST,UG_ES,false,"convierte a minúsculas|convierte en minúsculas"},
 {UG_JSON,UG_UNIT_LIST,UG_ES,false,"convierte a un arreglo json|convierte en una matriz json"},
 {UG_SORT,UG_UNIT_LIST,UG_PT,false,"ordene alfabeticamente|ordenar alfabeticamente|ordene em ordem alfabética"},
 {UG_SORT,UG_UNIT_LIST,UG_PT,true,"ordene em ordem alfabética inversa|ordene em ordem decrescente"},
 {UG_REVERSE,UG_UNIT_LIST,UG_PT,false,"inverta a lista|inverter a lista|inverta a ordem"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_PT,false,"remova duplicatas|remover duplicatas|elimine duplicados"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_PT,false,"ordene por comprimento|ordenar por comprimento"},
 {UG_COUNT,UG_UNIT_LIST,UG_PT,false,"conte os itens|contar itens"},
 {UG_COUNT,UG_UNIT_WORD,UG_PT,false,"conte as palavras|contar palavras"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_PT,false,"numere os itens|numere a lista"},
 {UG_BULLETS,UG_UNIT_LIST,UG_PT,false,"faça uma lista com marcadores|converta em lista com marcadores"},
 {UG_UPPER,UG_UNIT_LIST,UG_PT,false,"converta para maiúsculas|escreva em maiúsculas"},
 {UG_LOWER,UG_UNIT_LIST,UG_PT,false,"converta para minúsculas|escreva em minúsculas"},
 {UG_JSON,UG_UNIT_LIST,UG_PT,false,"converta para uma matriz json|converta para um array json"},
 {UG_SORT,UG_UNIT_LIST,UG_IT,false,"ordina alfabeticamente|ordina in ordine alfabetico"},
 {UG_SORT,UG_UNIT_LIST,UG_IT,true,"ordina in ordine alfabetico inverso|ordina in ordine decrescente"},
 {UG_REVERSE,UG_UNIT_LIST,UG_IT,false,"inverti la lista|inverti l'ordine|inverti l'elenco"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_IT,false,"rimuovi i duplicati|elimina i duplicati"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_IT,false,"ordina per lunghezza"},
 {UG_COUNT,UG_UNIT_LIST,UG_IT,false,"conta gli elementi"},
 {UG_COUNT,UG_UNIT_WORD,UG_IT,false,"conta le parole"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_IT,false,"numera gli elementi|numera l'elenco"},
 {UG_BULLETS,UG_UNIT_LIST,UG_IT,false,"crea un elenco puntato|converti in elenco puntato"},
 {UG_UPPER,UG_UNIT_LIST,UG_IT,false,"converti in maiuscolo|scrivi in maiuscolo"},
 {UG_LOWER,UG_UNIT_LIST,UG_IT,false,"converti in minuscolo|scrivi in minuscolo"},
 {UG_JSON,UG_UNIT_LIST,UG_IT,false,"converti in un array json"},
 {UG_SORT,UG_UNIT_LIST,UG_RU,false,"отсортируй по алфавиту|отсортируйте по алфавиту|расположи по алфавиту"},
 {UG_SORT,UG_UNIT_LIST,UG_RU,true,"отсортируй в обратном алфавитном порядке"},
 {UG_REVERSE,UG_UNIT_LIST,UG_RU,false,"обрати порядок|измени порядок на обратный|переверни список"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_RU,false,"удали дубликаты|удалите дубликаты|удали повторы"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_RU,false,"отсортируй по длине"},
 {UG_COUNT,UG_UNIT_LIST,UG_RU,false,"посчитай элементы|подсчитай элементы"},
 {UG_COUNT,UG_UNIT_WORD,UG_RU,false,"посчитай слова|подсчитай слова"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_RU,false,"пронумеруй элементы|пронумеруй список"},
 {UG_BULLETS,UG_UNIT_LIST,UG_RU,false,"сделай маркированный список"},
 {UG_UPPER,UG_UNIT_LIST,UG_RU,false,"преобразуй в верхний регистр|напиши заглавными буквами"},
 {UG_LOWER,UG_UNIT_LIST,UG_RU,false,"преобразуй в нижний регистр|напиши строчными буквами"},
 {UG_JSON,UG_UNIT_LIST,UG_RU,false,"преобразуй в массив json"},
 {UG_SORT,UG_UNIT_LIST,UG_HI,false,"वर्णानुक्रम में क्रमबद्ध करें|वर्णानुक्रम में लगाएँ"},
 {UG_REVERSE,UG_UNIT_LIST,UG_HI,false,"सूची उलटें|क्रम उलट दें"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_HI,false,"दोहराव हटाएँ|डुप्लिकेट हटाएँ"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_HI,false,"लंबाई के अनुसार क्रमबद्ध करें"},
 {UG_COUNT,UG_UNIT_LIST,UG_HI,false,"आइटम गिनें|तत्व गिनें"},
 {UG_COUNT,UG_UNIT_WORD,UG_HI,false,"शब्द गिनें"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_HI,false,"क्रमांकित सूची बनाएँ"},
 {UG_BULLETS,UG_UNIT_LIST,UG_HI,false,"बुलेट सूची बनाएँ"},
 {UG_JSON,UG_UNIT_LIST,UG_HI,false,"json सरणी में बदलें"},
 {UG_SORT,UG_UNIT_LIST,UG_ZH,false,"按字母顺序排列|按字母顺序排序"},
 {UG_SORT,UG_UNIT_LIST,UG_ZH,true,"按字母逆序排列|降序排列"},
 {UG_REVERSE,UG_UNIT_LIST,UG_ZH,false,"反转列表|倒序排列|颠倒顺序"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_ZH,false,"删除重复项|去重"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_ZH,false,"按长度排序"},
 {UG_COUNT,UG_UNIT_LIST,UG_ZH,false,"计算项目数|数一数项目"},
 {UG_COUNT,UG_UNIT_LINE,UG_ZH,false,"统计行数"},
 {UG_COUNT,UG_UNIT_SENTENCE,UG_ZH,false,"统计句子数"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_ZH,false,"给列表编号|生成编号列表"},
 {UG_BULLETS,UG_UNIT_LIST,UG_ZH,false,"转换为项目符号列表"},
 {UG_UPPER,UG_UNIT_LIST,UG_ZH,false,"转换为大写|改成大写"},
 {UG_LOWER,UG_UNIT_LIST,UG_ZH,false,"转换为小写|改成小写"},
 {UG_JSON,UG_UNIT_LIST,UG_ZH,false,"转换为json数组"},
 {UG_SORT,UG_UNIT_LIST,UG_JA,false,"昇順に並べ替えて|アルファベット順に並べ替えて|昇順に整列"},
 {UG_SORT,UG_UNIT_LIST,UG_JA,true,"降順に並べ替えて|降順に整列"},
 {UG_REVERSE,UG_UNIT_LIST,UG_JA,false,"逆順にして|リストを逆順にして|項目を逆順にして"},
 {UG_UNIQUE,UG_UNIT_LIST,UG_JA,false,"重複を除去して|重複項目を削除して|重複を削除"},
 {UG_SORT_LENGTH,UG_UNIT_LIST,UG_JA,false,"長さ順に並べ替えて|長さの短い順に整列"},
 {UG_COUNT,UG_UNIT_LIST,UG_JA,false,"項目数を数えて|要素数を数えて"},
 {UG_COUNT,UG_UNIT_LINE,UG_JA,false,"行数を数えて"},
 {UG_COUNT,UG_UNIT_SENTENCE,UG_JA,false,"文数を数えて"},
 {UG_NUMBERED,UG_UNIT_LIST,UG_JA,false,"項目に番号を付けて|番号付きリストにして"},
 {UG_BULLETS,UG_UNIT_LIST,UG_JA,false,"箇条書きにして"},
 {UG_UPPER,UG_UNIT_LIST,UG_JA,false,"大文字に変換して|すべて大文字にして"},
 {UG_LOWER,UG_UNIT_LIST,UG_JA,false,"小文字に変換して|すべて小文字にして"},
 {UG_JSON,UG_UNIT_LIST,UG_JA,false,"json配列に変換して|JSON配列にして"}
};
static bool numeric_command(const char *s,UgTransform *p){
 const char *q=s;UgOperation op;
 if(ug_take_alias(&q,"take the first|get the first|select the first|keep the first"))op=UG_FIRST;
 else if(ug_take_alias(&q,"take the last|get the last|select the last|keep the last"))op=UG_LAST;
 else if(ug_take_alias(&q,"take item|select item|select element|get item|extract item"))op=UG_INDEX;
 else if(ug_take_alias(&q,"rotate the list by|rotate by"))op=UG_ROTATE;
 else if(ug_take_alias(&q,"drop the first|remove the first|skip the first"))op=UG_DROP_FIRST;
 else if(ug_take_alias(&q,"drop the last|remove the last|skip the last"))op=UG_DROP_LAST;
 else if(ug_take_alias(&q,"take every|keep every|select every"))op=UG_EVERY;
 else if(ug_take_alias(&q,"take items from|select items from|keep items from"))op=UG_RANGE;
 else return false;
 size_t n=0,bytes=0;if(!ug_parse_count(q,UG_EN,&n,&bytes)||n==0)return false;
 q+=bytes;while(isspace((unsigned char)*q))q++;
 UgUnit unit=UG_UNIT_LIST;
 if(op==UG_RANGE){
   size_t end=0;if(!ug_take_alias(&q,"to|through")||!ug_parse_count(q,UG_EN,&p->limit,&end)||p->limit<n)return false;
   q+=end;while(isspace((unsigned char)*q))q++;
   if(*q)return false;
 }else if(op==UG_ROTATE){if(*q&&!ug_has_alias(q,"positions|places|items"))return false;}
 else if(op==UG_INDEX){if(*q)return false;}
 else if(ug_has_alias(q,"items|elements|entries|item|element|entry")){}
 else if(ug_has_alias(q,"words|word"))unit=UG_UNIT_WORD;
 else if(ug_has_alias(q,"sentences|sentence"))unit=UG_UNIT_SENTENCE;
 else if(ug_has_alias(q,"lines|line"))unit=UG_UNIT_LINE;
 else if(ug_has_alias(q,"paragraphs|paragraph"))unit=UG_UNIT_PARAGRAPH;
 else return false;
 p->op=op;p->unit=unit;p->n=n;return true;
}
static bool quoted(const char **s,char **value){
 const char *p=*s;while(isspace((unsigned char)*p))p++;
 static const char *const opens[]={"\"","'","“","‘","«","「","『","\x60"};
 static const char *const closes[]={"\"","'","”","’","»","」","』","\x60"};
 for(size_t i=0;i<sizeof opens/sizeof *opens;i++){
  size_t a=strlen(opens[i]),b=strlen(closes[i]);if(strncmp(p,opens[i],a))continue;
  p+=a;const char *z=strstr(p,closes[i]);if(!z||(size_t)(z-p)>UG_MAX_TERM)return false;
  *value=chat_slice(p,(size_t)(z-p));if(!*value)return false;
  *s=z+b;while(isspace((unsigned char)**s))(*s)++;return true;
 }
 return false;
}
/* Typed predicate operands are consumed in full. The comparison is a
 * canonical operation; surface language determines neither its arithmetic
 * nor how the original source is subsequently selected. */
typedef struct {UgLocale locale;const char *number,*length;const char *compare[6];} PredicateGrammar;
static const PredicateGrammar predicates[]={
 {UG_EN,"keep numbers|select numbers|filter numbers","keep items with length|select items with length|keep items whose length is",{"equal to|exactly|=|==","not equal to|!=","less than|below|<","at most|less than or equal to|<=","greater than|above|>","at least|greater than or equal to|>="}},
 {UG_FR,"gardez les nombres|sélectionnez les nombres","gardez les éléments de longueur",{"égaux à|égale à|=","différents de|!=","inférieurs à|<","au plus|<=","supérieurs à|>","au moins|>="}},
 {UG_ES,"conserva los números|selecciona los números","conserva los elementos de longitud",{"iguales a|=","distintos de|!=","menores que|<","como máximo|<=","mayores que|>","como mínimo|>="}},
 {UG_PT,"mantenha os números|selecione os números","mantenha os itens de comprimento",{"iguais a|=","diferentes de|!=","menores que|<","no máximo|<=","maiores que|>","no mínimo|>="}},
 {UG_IT,"mantieni i numeri|seleziona i numeri","mantieni gli elementi di lunghezza",{"uguali a|=","diversi da|!=","minori di|<","al massimo|<=","maggiori di|>","almeno|>="}},
 {UG_RU,"оставь числа","оставь элементы длиной",{"равные|=","не равные|!=","меньше|<","не больше|<=","больше|>","не меньше|>="}},
 {UG_HI,"संख्याएँ चुनें","लंबाई वाले आइटम चुनें",{"=","!=","<","<=",">",">="}},
 {UG_ZH,"保留数值|筛选数值","保留长度|筛选长度",{"等于|=","不等于|!=","小于|<","不大于|<=","大于|>","不小于|>="}},
 {UG_JA,"数値を選択|数値を抽出","文字数で項目を選択",{"=","!=","<","<=",">",">="}}
};
static bool predicate_command(const char *s,UgTransform *p){
 for(size_t i=0;i<sizeof predicates/sizeof *predicates;i++){
  const PredicateGrammar *g=&predicates[i];const char *a=s;
  UgOperation op=UG_NUM_FILTER;
  if(!ug_take_alias(&a,g->number)){
   a=s;op=UG_LENGTH_FILTER;if(!ug_take_alias(&a,g->length))continue;
  }
  /* Long operators must win over their prefixes. */
  const UgComparison order[]={UG_CMP_LE,UG_CMP_GE,UG_CMP_NE,UG_CMP_EQ,UG_CMP_LT,UG_CMP_GT};
  for(size_t j=0;j<sizeof order/sizeof *order;j++){
   UgComparison cmp=order[j];const char *q=a;
   if(!ug_take_alias(&q,g->compare[cmp]))continue;
   if(op==UG_LENGTH_FILTER){
    size_t n=0,used=0;
    if(!ug_parse_count(q,g->locale,&n,&used))continue;
    q+=used;while(isspace((unsigned char)*q))q++;
    if(*q&&!ug_has_alias(q,"characters|character|caractères|caracteres|caratteri"))continue;
    p->n=n;
   }else{
    long double value=0;if(!ug_decimal(q,&value))continue;
    p->term=chat_slice(q,strlen(q));if(!p->term)return false;
   }
   p->op=op;p->locale=g->locale;p->comparison=cmp;return true;
  }
 }
 return false;
}
static bool literal_command(const char *s,UgTransform *p){
 const char *q=s;UgOperation op;
 if(ug_take_alias(&q,"replace"))op=UG_REPLACE;
 else if(ug_take_alias(&q,"remove all occurrences of|remove the exact text|remove literal"))op=UG_REMOVE;
 else if(ug_take_alias(&q,"prefix with|prepend"))op=UG_PREFIX;
 else if(ug_take_alias(&q,"suffix with|append"))op=UG_SUFFIX;
 else if(ug_take_alias(&q,"join with|join the items using"))op=UG_JOIN;
 else if(ug_take_alias(&q,"split on|split by|split using"))op=UG_SPLIT;
 else if(ug_take_alias(&q,"keep items containing|select items containing|filter items containing"))op=UG_SELECT;
 else if(ug_take_alias(&q,"exclude items containing|remove items containing"))op=UG_EXCLUDE;
 else if(ug_take_alias(&q,"keep items starting with|select items starting with|keep items beginning with"))op=UG_STARTS;
 else if(ug_take_alias(&q,"keep items ending with|select items ending with"))op=UG_ENDS;
 else if(ug_take_alias(&q,"keep items equal to|select items exactly matching"))op=UG_EXACT;
 else if(ug_take_alias(&q,"exclude items equal to|remove items exactly matching"))op=UG_NOT_EXACT;
 else if(ug_take_alias(&q,"exclude items starting with|remove items starting with"))op=UG_NOT_STARTS;
 else if(ug_take_alias(&q,"exclude items ending with|remove items ending with"))op=UG_NOT_ENDS;
 else if(ug_take_alias(&q,"remplacez|remplacer")){op=UG_REPLACE;p->locale=UG_FR;}
 else if(ug_take_alias(&q,"reemplaza|reemplazar")){op=UG_REPLACE;p->locale=UG_ES;}
 else if(ug_take_alias(&q,"substitua|substituir")){op=UG_REPLACE;p->locale=UG_PT;}
 else if(ug_take_alias(&q,"sostituisci|sostituire")){op=UG_REPLACE;p->locale=UG_IT;}
 else if(ug_take_alias(&q,"замени|замените")){op=UG_REPLACE;p->locale=UG_RU;}
 else return false;
 char *a=NULL,*b=NULL;
 bool ok=quoted(&q,&a);
 if(ok&&op==UG_REPLACE){
  const char *link[]={"with|by","par","por","por","con","на","से","为","を"};
  ok=ug_take_alias(&q,link[p->locale])&&quoted(&q,&b);
 }
 if(ok&&*q)ok=false;
 if(ok&&(!a||(!*a&&op!=UG_JOIN&&op!=UG_PREFIX&&op!=UG_SUFFIX)))ok=false;
 if(!ok){free(a);free(b);return false;}
 p->op=op;p->term=a;p->second=b;return true;
}
bool ug_transform_command(const char *head,UgTransform *p){
 memset(p,0,sizeof *p);p->locale=UG_EN;
 char *clean=chat_trim(head);if(!clean)return false;
 const char *s=clean;
 ug_take_alias(&s,"please|please,|s'il vous plaît|por favor|пожалуйста");
 for(size_t i=0;i<sizeof commands/sizeof commands[0];i++)if(ug_has_alias(s,commands[i].aliases)){
  p->op=commands[i].op;p->locale=commands[i].l;p->unit=commands[i].unit;p->descending=commands[i].descending;break;
 }
 if(p->op==UG_NONE)predicate_command(s,p);
 if(p->op==UG_NONE)numeric_command(s,p);
 if(p->op==UG_NONE)literal_command(s,p);
 free(clean);
 if(p->op==UG_NONE)return true;
 p->recognized=true;
 return true;
}
/* Resolve a single explicit prior-response coordinate without interpreting
 * the response itself as instructions. The same ownership grammar is used
 * for single transforms and compound operation sequences. A bare "it" or
 * an unqualified command never selects a previous response implicitly. */
bool ug_prior_command(const char *input,char **command){
 *command=NULL;
 static const char *const suffix[]={
  " in the previous answer"," of the previous answer"," from the previous answer",
  " in your previous answer"," of your previous answer"," from your previous answer",
  " in your previous response"," of your previous response"," from your previous response",
  " in the previous response"," of the previous response"," from the previous response",
  " dans la réponse précédente"," de la réponse précédente"," dans votre réponse précédente",
  " de la respuesta anterior"," en la respuesta anterior"," de tu respuesta anterior",
  " da resposta anterior"," na resposta anterior"," da sua resposta anterior",
  " della risposta precedente"," nella risposta precedente",
  " в предыдущем ответе"," из предыдущего ответа",
  " in der vorherigen Antwort"," aus der vorherigen Antwort",
  " पिछले उत्तर में"," पिछले उत्तर से","（前の回答）","（直前の回答）","（上一条回答）"
 };
 static const char *const prefix[]={
  "using the previous answer,","using your previous answer,","using your previous response,",
  "from the previous answer,","from your previous response,","on the previous answer,",
  "en utilisant la réponse précédente,","à partir de la réponse précédente,",
  "usando la respuesta anterior,","a partir de la respuesta anterior,",
  "usando a resposta anterior,","a partir da resposta anterior,",
  "usando la risposta precedente,","a partire dalla risposta precedente,",
  "используя предыдущий ответ,","из предыдущего ответа,",
  "पिछले उत्तर से,","使用上一条回答，","根据上一条回答，",
  "直前の回答を使って、","前の回答を使って、"
 };
 char *clean=ug_clean(input);if(!clean)return false;
 size_t n=strlen(clean),head=0,tail=0;
 for(size_t i=0;i<sizeof prefix/sizeof *prefix;i++){
  size_t w=strlen(prefix[i]);
  if(n>w&&w>head&&ug_starts(clean,prefix[i]))head=w;
 }
 for(size_t i=0;i<sizeof suffix/sizeof *suffix;i++){
  size_t w=strlen(suffix[i]);
  if(n>w&&w>tail&&ug_ends(clean,suffix[i]))tail=w;
 }
 /* Redundant or competing owner wrappers are not one operation grammar. */
 if(head&&tail){free(clean);return true;}
 if(head||tail){
  char *raw=chat_slice(clean+head,n-head-tail);
  if(!raw){free(clean);return false;}
  *command=chat_trim(raw);free(raw);
  if(!*command){free(clean);return false;}
  if(!**command){free(*command);*command=NULL;}
 }
 free(clean);return true;
}
bool ug_transform_parse(const char *input,const char *previous,UgTransform *p){
 memset(p,0,sizeof *p);p->locale=UG_EN;
 size_t width=0;const char *z=ug_colon(input,&width);char *head=NULL;
 if(z){char *r=chat_slice(input,(size_t)(z-input));if(!r)return false;head=ug_clean(r);free(r);}
 else{
  if(!ug_prior_command(input,&head))return false;
  p->previous=head!=NULL;
 }
 if(!head)return true;
 bool prior=p->previous;bool ok=ug_transform_command(head,p);free(head);p->previous=prior;
 if(!ok||!p->recognized)return ok;
 const char *body=z?z+width:previous;
 if(!body)return true;
 /* Accepted response bytes are data; do not unquote or trim them. */
 p->source=prior?chat_dup(body):ug_operand(body,strlen(body));if(!p->source)return false;
 p->valid=(*p->source!=0||p->op==UG_COUNT)&&strlen(p->source)<=UG_MAX_OUTPUT&&chat_utf8(p->source);
 return true;
}
void ug_transform_free(UgTransform *p){free(p->source);free(p->term);free(p->second);memset(p,0,sizeof *p);}
