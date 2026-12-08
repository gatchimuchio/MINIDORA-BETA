//! Exact arithmetic and an inherited non-neural character sequence model.
//! Model probabilities rank surface candidates; they never establish facts.
use minidora_domain::{Calculation, Guarantee, Intent, Result, canonical, failure, identity};
use num_bigint::BigInt;
use num_rational::BigRational;
use num_traits::{One, Signed, Zero};
use regex::Regex;
use serde::{Deserialize, Serialize};
use std::collections::{BTreeMap, BTreeSet};
use std::str::FromStr;
use std::sync::OnceLock;
use std::time::{Duration, Instant};
use unicode_normalization::UnicodeNormalization;

const EOS: &str = "<EOS>";
const UNK: &str = "<UNK>";
const BOS: &str = "<BOS>";
const MAX_EXPRESSION_BYTES: usize = 8192;
const MAX_NUMBER_DIGITS: usize = 1024;
const MAX_NESTING: usize = 64;
const MAX_OPERATIONS: usize = 2048;
const MAX_INTEGER_BITS: u64 = 32768;
// Bounded exact-model admission, distinct from a machine-wide resource claim.
const MAX_MODEL_BYTES: usize = 16_384;
const MAX_MODEL_TOKENS: usize = 16_384;
const MAX_MODEL_CONTEXTS: usize = 65_536;
const MAX_MODEL_TRANSITIONS: usize = 262_144;
const MAX_MODEL_VOCABULARY: usize = 4096;
const MAX_PROBABILITY_BITS: u64 = 8192;
fn model_deadline() -> Instant {
    Instant::now() + Duration::from_secs(30)
}
fn poll_model(deadline: Instant) -> Result<()> {
    if Instant::now() >= deadline {
        return Err(failure(
            "MODEL_DEADLINE",
            "the task's absolute deadline elapsed during exact language computation",
        ));
    }
    Ok(())
}
fn model_bytes(length: usize) -> Result<()> {
    if length > MAX_MODEL_BYTES {
        return Err(failure(
            "MODEL_RESOURCE_LIMIT",
            "model source/sequence exceeds the explicit 16384-byte envelope",
        ));
    }
    Ok(())
}

pub(crate) fn model_source_bytes_fit(documents: &[String]) -> bool {
    let combined = documents
        .iter()
        .map(String::len)
        .fold(documents.len().saturating_sub(1), usize::saturating_add);
    combined <= MAX_MODEL_BYTES
        && documents.iter().all(|text| {
            let normalized = text.nfkc().collect::<String>().replace("\r\n", "\n");
            normalized.len() <= MAX_MODEL_BYTES
        })
}

fn probability_product(
    left: BigRational,
    right: BigRational,
    deadline: Instant,
) -> Result<BigRational> {
    poll_model(deadline)?;
    // Bound the unreduced multiplication before allocating. Rejecting an
    // expensive exact product is explicit; no digits or probability are faked.
    if left.numer().bits().saturating_add(right.numer().bits()) > MAX_PROBABILITY_BITS
        || left.denom().bits().saturating_add(right.denom().bits()) > MAX_PROBABILITY_BITS
    {
        return Err(failure(
            "MODEL_RESOURCE_LIMIT",
            "exact probability multiplication exceeds the 8192-bit operation envelope",
        ));
    }
    let product = left * right;
    if product.numer().bits() > MAX_PROBABILITY_BITS
        || product.denom().bits() > MAX_PROBABILITY_BITS
    {
        return Err(failure(
            "MODEL_RESOURCE_LIMIT",
            "exact probability exceeds the 8192-bit result envelope",
        ));
    }
    poll_model(deadline)?;
    Ok(product)
}

/// Exact rational arithmetic, without eval, floating point, names or calls.
/// Limits are this parser's explicit admission envelope, not machine-wide limits.
pub fn calculate(expression: &str) -> Result<Calculation> {
    if expression.len() > MAX_EXPRESSION_BYTES {
        return Err(failure("EXPRESSION_LIMIT", "expression exceeds 8192 bytes"));
    }
    let normalized = normalize_expression(expression);
    if let Some(calculation) = calculate_unit_addition(expression, &normalized)? {
        return Ok(calculation);
    }
    let mut parser = ExpressionParser {
        text: normalized.as_bytes(),
        at: 0,
        operations: 0,
        steps: Vec::new(),
    };
    let value = parser.expression(0)?;
    parser.space();
    if parser.at != parser.text.len() {
        return Err(failure(
            "INVALID_EXPRESSION",
            format!("unexpected input at byte {}", parser.at),
        ));
    }
    Ok(Calculation {
        expression: expression.into(),
        exact_value: rational_text(&value),
        steps: parser.steps,
    })
}

/// Core-approved Japanese explanation surfaces for one retained calculation.
/// Every candidate carries the same source expression, exact steps and result;
/// sequence probabilities only choose wording and never supply arithmetic.
pub(crate) fn calculation_explanation_surfaces(calculation: &Calculation) -> Vec<String> {
    let steps = if calculation.steps.is_empty() {
        "演算過程はありません。".to_owned()
    } else {
        calculation.steps.join("\n")
    };
    if calculation.steps.is_empty() {
        vec![
            format!(
                "計算式「{}」の値を確認します。{}答えは{}です。",
                calculation.expression, steps, calculation.exact_value
            ),
            format!(
                "「{}」は演算のない式です。{}計算結果は{}です。",
                calculation.expression, steps, calculation.exact_value
            ),
        ]
    } else {
        vec![
            format!(
                "計算式「{}」を順に計算します。\n{}\nしたがって、答えは{}です。",
                calculation.expression, steps, calculation.exact_value
            ),
            format!(
                "「{}」の計算過程を示します。\n{}\n計算結果は{}です。",
                calculation.expression, steps, calculation.exact_value
            ),
        ]
    }
}

/// Keep every Core-authored proof and disclaimer unit intact while offering
/// two equivalent, non-factual transitions for native sequence ranking.
pub(crate) fn relation_explanation_surfaces(units: &[String]) -> Vec<String> {
    let exact = units.join("\n");
    if units.len() < 3 {
        return vec![exact];
    }
    let evidence = units[1..units.len() - 1].join("\n");
    if evidence.is_empty() {
        return vec![exact];
    }
    let opening = &units[0];
    let disclosure = &units[units.len() - 1];
    vec![
        format!("{opening}\n根拠のつながりは次のとおりです。\n{evidence}\n{disclosure}"),
        format!("{opening}\n結論を支える記録を順に示します。\n{evidence}\n{disclosure}"),
    ]
}

/// Compose a source-grounded profile from Core-approved relation units. The
/// model may rank only two nonfactual transitions; every claim, provenance
/// unit and disclosure remains byte-for-byte present in either surface.
pub(crate) fn relation_profile_surfaces(units: &[String]) -> Vec<String> {
    let exact = units.join("\n");
    if units.len() < 3 {
        return vec![exact];
    }
    let claims = units[1..units.len() - 1].join("\n");
    if claims.is_empty() {
        return vec![exact];
    }
    let opening = &units[0];
    let disclosure = &units[units.len() - 1];
    vec![
        format!(
            "{opening}\n保存記録に含まれる関係を、根拠区分を保って紹介します。\n{claims}\n{disclosure}"
        ),
        format!(
            "{opening}\n会話に記録された内容から、次の紹介文案をまとめました。\n{claims}\n{disclosure}"
        ),
    ]
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct SequenceValue {
    pub exact_value: String,
    pub artifact_sha256: String,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct CalculationReferenceUse {
    pub step_id: String,
    pub expression_start: usize,
    pub expression_end: usize,
    pub occurrence: usize,
    pub exact_value: String,
    pub artifact_sha256: String,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct ResolvedSequenceCalculation {
    pub evaluated_expression: String,
    pub calculation: Calculation,
    pub consumed: Vec<CalculationReferenceUse>,
}

pub(crate) struct CalculationAction<'a> {
    expression: &'a str,
    requires: Option<&'a [String]>,
}

impl<'a> CalculationAction<'a> {
    pub(crate) fn bind(intent: &'a Intent) -> Option<Self> {
        let (expression, requires) = match intent {
            Intent::Calculate { expression } => (expression.as_str(), None),
            Intent::CalculateFromRequestItems {
                expression,
                requires,
            } => (expression.as_str(), Some(requires.as_slice())),
            _ => return None,
        };
        Some(Self {
            expression,
            requires,
        })
    }

    pub(crate) fn with_references(expression: &'a str, requires: &'a [String]) -> Self {
        Self {
            expression,
            requires: Some(requires),
        }
    }

    pub(crate) fn is_literal(&self) -> bool {
        self.requires.is_none()
    }

    pub(crate) fn requires(&self) -> &'a [String] {
        self.requires.unwrap_or_default()
    }

    pub(crate) fn reference_source(&self, reference: &str) -> Option<&'a str> {
        self.requires()
            .iter()
            .find(|node| node.as_str() == reference)
            .or_else(|| {
                self.requires().iter().find(|node| {
                    reference
                        .strip_prefix(node.as_str())
                        .is_some_and(|suffix| suffix.starts_with('-'))
                })
            })
            .map(String::as_str)
    }

    pub(crate) fn observe_literal(&self) -> Result<Calculation> {
        if !self.is_literal() {
            return Err(calculation_reference_mismatch());
        }
        calculate(self.expression)
    }

    pub(crate) fn observe(
        &self,
        values: &BTreeMap<String, SequenceValue>,
        consumed: &BTreeMap<String, String>,
    ) -> Result<CalculationObservation> {
        if self.is_literal() {
            if !consumed.is_empty() {
                return Err(calculation_reference_mismatch());
            }
            return Ok(CalculationObservation::Literal(self.observe_literal()?));
        }

        let resolved = calculate_sequence_expression(self.expression, values)?;
        let declared: BTreeSet<_> = self.requires().iter().collect();
        if declared.len() != self.requires().len() || !consumed.keys().eq(declared) {
            return Err(calculation_reference_mismatch());
        }
        let mut used = BTreeSet::new();
        for reference in &resolved.consumed {
            let node = self
                .reference_source(&reference.step_id)
                .ok_or_else(calculation_reference_mismatch)?;
            if consumed.get(node) != Some(&reference.artifact_sha256) {
                return Err(calculation_reference_mismatch());
            }
            used.insert(node);
        }
        if used.len() != consumed.len() {
            return Err(calculation_reference_mismatch());
        }
        Ok(CalculationObservation::Referenced(resolved))
    }

    /// Check the legacy proof representation before replaying it with verified
    /// operand values and observed prerequisite hashes.
    pub(crate) fn decode_observation(&self, bytes: &[u8]) -> Result<CalculationObservation> {
        let observation = if self.is_literal() {
            CalculationObservation::Literal(serde_json::from_slice(bytes)?)
        } else {
            CalculationObservation::Referenced(serde_json::from_slice(bytes)?)
        };
        let expression_matches = match &observation {
            CalculationObservation::Literal(value) => value.expression == self.expression,
            CalculationObservation::Referenced(value) => {
                value.calculation.expression == value.evaluated_expression
            }
        };
        if !expression_matches || observation.proof_bytes()? != bytes {
            return Err(failure(
                "CALCULATION_PROOF_MISMATCH",
                "Saved calculation proof differs from its canonical form or expression.",
            ));
        }
        Ok(observation)
    }
}

fn calculation_reference_mismatch() -> minidora_domain::Error {
    failure(
        "BRANCH_REFERENCE_MISMATCH",
        "Consumed values do not match the observed prerequisite artifacts.",
    )
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) enum CalculationObservation {
    Literal(Calculation),
    Referenced(ResolvedSequenceCalculation),
}

impl CalculationObservation {
    pub(crate) fn calculation(&self) -> &Calculation {
        match self {
            Self::Literal(value) => value,
            Self::Referenced(value) => &value.calculation,
        }
    }

    pub(crate) fn consumed(&self) -> &[CalculationReferenceUse] {
        match self {
            Self::Literal(_) => &[],
            Self::Referenced(value) => &value.consumed,
        }
    }

    pub(crate) fn proof_bytes(&self) -> Result<Vec<u8>> {
        match self {
            Self::Literal(value) => canonical(value),
            Self::Referenced(value) => canonical(value),
        }
    }
}

fn sequence_value_literal(value: &str) -> Result<(String, bool)> {
    if value.len() > MAX_EXPRESSION_BYTES {
        return Err(failure(
            "CALCULATION_REFERENCE_LIMIT",
            "exact upstream value exceeds the expression substitution envelope",
        ));
    }
    if let Ok(rational) = BigRational::from_str(value)
        && rational_text(&rational) == value
    {
        return Ok((format!("({value})"), false));
    }

    static QUANTITY_UNIT: OnceLock<Regex> = OnceLock::new();
    let unit_pattern = QUANTITY_UNIT.get_or_init(|| {
        Regex::new(r"^[A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63}$")
            .expect("sequence quantity unit pattern is static")
    });
    if let Some((number, unit)) = value.rsplit_once(' ')
        && unit_pattern.is_match(unit)
        && let Ok(rational) = BigRational::from_str(number)
        && rational_text(&rational) == number
    {
        // Unit addition accepts a bare number+unit pair, not a parenthesized
        // unit expression; the existing calculator rejects other operations.
        return Ok((format!("{number} {unit}"), true));
    }
    Err(failure(
        "CALCULATION_REFERENCE_VALUE",
        "upstream result is neither a canonical rational nor a supported exact quantity",
    ))
}

fn normalize_expression(expression: &str) -> String {
    expression
        .nfkc()
        .collect::<String>()
        .replace('×', "*")
        .replace('÷', "/")
        .replace('−', "-")
}

/// Replace explicit `@{step-id}` references with the exact scalar produced by
/// an earlier step. Rational values retain grouping; exact quantity values use
/// the existing calculator's bounded unit-addition grammar. The SHA-256 and
/// occurrence ranges are retained so Core can prove the consumed artifacts.
pub fn calculate_sequence_expression(
    expression: &str,
    prior_values: &BTreeMap<String, SequenceValue>,
) -> Result<ResolvedSequenceCalculation> {
    if expression.len() > MAX_EXPRESSION_BYTES {
        return Err(failure(
            "EXPRESSION_LIMIT",
            "sequence expression exceeds 8192 source bytes",
        ));
    }
    let mut evaluated_expression = String::with_capacity(expression.len());
    let mut consumed = Vec::new();
    let mut quantity_ranges = Vec::new();
    let mut cursor = 0usize;
    while let Some(relative_start) = expression[cursor..].find("@{") {
        let start = cursor + relative_start;
        let id_start = start + 2;
        let relative_end = expression[id_start..].find('}').ok_or_else(|| {
            failure(
                "CALCULATION_REFERENCE_SYNTAX",
                "calculation reference is missing its closing brace",
            )
        })?;
        let end = id_start + relative_end;
        let id = &expression[id_start..end];
        let mut id_bytes = id.bytes();
        if !id_bytes
            .next()
            .is_some_and(|byte| byte.is_ascii_alphabetic())
            || id.len() > 32
            || !id_bytes.all(|byte| byte.is_ascii_alphanumeric() || byte == b'_' || byte == b'-')
        {
            return Err(failure(
                "CALCULATION_REFERENCE_ID",
                "calculation references require a valid ASCII step ID",
            ));
        }
        let prior = prior_values.get(id).ok_or_else(|| {
            failure(
                "CALCULATION_REFERENCE_UNAVAILABLE",
                format!("step {id} has no actual earlier calculation artifact"),
            )
        })?;
        if prior.artifact_sha256.len() != 64
            || !prior
                .artifact_sha256
                .bytes()
                .all(|byte| byte.is_ascii_digit() || (b'a'..=b'f').contains(&byte))
        {
            return Err(failure(
                "INVALID_ARTIFACT_REFERENCE",
                "a consumed calculation requires a canonical lowercase SHA-256 artifact ID",
            ));
        }
        let (literal, is_quantity) = sequence_value_literal(&prior.exact_value)?;
        let next_len = evaluated_expression
            .len()
            .saturating_add(start - cursor)
            .saturating_add(literal.len());
        if next_len > MAX_EXPRESSION_BYTES {
            return Err(failure(
                "EXPRESSION_LIMIT",
                "resolved sequence expression exceeds 8192 bytes",
            ));
        }
        evaluated_expression.push_str(&expression[cursor..start]);
        let literal_start = evaluated_expression.len();
        evaluated_expression.push_str(&literal);
        if is_quantity {
            quantity_ranges.push((literal_start, evaluated_expression.len()));
        }
        consumed.push(CalculationReferenceUse {
            step_id: id.to_string(),
            expression_start: start,
            expression_end: end + 1,
            occurrence: consumed.len(),
            exact_value: prior.exact_value.clone(),
            artifact_sha256: prior.artifact_sha256.clone(),
        });
        cursor = end + 1;
    }
    if evaluated_expression
        .len()
        .saturating_add(expression.len().saturating_sub(cursor))
        > MAX_EXPRESSION_BYTES
    {
        return Err(failure(
            "EXPRESSION_LIMIT",
            "resolved sequence expression exceeds 8192 bytes",
        ));
    }
    evaluated_expression.push_str(&expression[cursor..]);
    if !quantity_ranges.is_empty() {
        let normalized = normalize_expression(&evaluated_expression);
        let captures = unit_addition_pattern().captures(&normalized);
        for (start, end) in quantity_ranges {
            let start = normalize_expression(&evaluated_expression[..start]).len();
            let end = normalize_expression(&evaluated_expression[..end]).len();
            let whole_operand = captures.as_ref().is_some_and(|captures| {
                [(1, 2), (4, 5)].into_iter().any(|(number, unit)| {
                    let number = captures.get(number).expect("operand number exists");
                    let unit = captures.get(unit).expect("operand unit exists");
                    // A source unary sign may precede the inserted quantity.
                    // Exponent signs, ratios and unit-label fragments may not.
                    let signed_start =
                        number.start() + usize::from(number.as_str().starts_with(['+', '-']));
                    (start == number.start() || start == signed_start) && end == unit.end()
                })
            });
            if !whole_operand {
                return Err(failure(
                    "CALCULATION_REFERENCE_CONTEXT",
                    "a quantity reference must be a complete operand in the supported addition/subtraction grammar; numeric/unit concatenation and other operators are unsupported",
                ));
            }
        }
    }
    let calculation = calculate(&evaluated_expression)?;
    Ok(ResolvedSequenceCalculation {
        evaluated_expression,
        calculation,
        consumed,
    })
}

/// Numeric tokens take precedence over an inferred unit suffix. This does not
/// certify expression syntax: the exact calculator still validates the entire
/// expression and enforces magnitude, exponent, depth and operation limits.
fn is_unitless_numeric_text(text: &str) -> bool {
    static NUMERIC: OnceLock<Regex> = OnceLock::new();
    NUMERIC
        .get_or_init(|| {
            Regex::new(
                r"^(?:(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?|[-+*/%^()]|[ \t\r\n])+$",
            )
            .expect("unitless numeric token pattern is static")
        })
        .is_match(text.trim())
}

pub(crate) fn decimal_quantity_parts(text: &str) -> Option<(&str, &str)> {
    if is_unitless_numeric_text(text) {
        return None;
    }
    static QUANTITY: OnceLock<Regex> = OnceLock::new();
    let captures = QUANTITY
        .get_or_init(|| {
            Regex::new(r"^\s*([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})\s*$")
                .expect("decimal quantity pattern is static")
        })
        .captures(text)?;
    let number = captures.get(1)?.as_str();
    if numeric_operand_prefix_len(text.trim_start()) > number.len() {
        return None;
    }
    Some((number, captures.get(2)?.as_str()))
}

// A quantity match must not shorten an exponent or a ratio to invent a unit.
fn numeric_operand_prefix_len(text: &str) -> usize {
    static PREFIX: OnceLock<Regex> = OnceLock::new();
    PREFIX
        .get_or_init(|| {
            Regex::new(r"^[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?(?:/[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)?")
                .expect("numeric operand prefix pattern is static")
        })
        .find(text)
        .map_or(0, |value| value.end())
}

fn unit_addition_pattern() -> &'static Regex {
    static PATTERN: OnceLock<Regex> = OnceLock::new();
    PATTERN.get_or_init(|| {
        Regex::new(r"^\s*([+-]?(?:[0-9]+/[0-9]+|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?))\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})\s*([+-])\s*([+-]?(?:[0-9]+/[0-9]+|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?))\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})\s*$")
            .expect("unit arithmetic expression pattern is static")
    })
}

fn calculate_unit_addition(original: &str, normalized: &str) -> Result<Option<Calculation>> {
    let Some(captures) = unit_addition_pattern().captures(normalized) else {
        return Ok(None);
    };
    for (number_index, unit_index) in [(1, 2), (4, 5)] {
        let number = captures.get(number_index).expect("operand number exists");
        let unit = captures.get(unit_index).expect("operand unit exists");
        let operand = &normalized[number.start()..unit.end()];
        if is_unitless_numeric_text(operand) || numeric_operand_prefix_len(operand) > number.len() {
            return Ok(None);
        }
    }
    let left = exact_rational(captures.get(1).expect("left value exists").as_str())?;
    let left_unit = captures.get(2).expect("left unit exists").as_str();
    let operation = captures.get(3).expect("operator exists").as_str();
    let right = exact_rational(captures.get(4).expect("right value exists").as_str())?;
    let right_unit = captures.get(5).expect("right unit exists").as_str();
    ExpressionParser::check(&left)?;
    ExpressionParser::check(&right)?;

    let (left_value, right_value, unit) = if left_unit == right_unit {
        (left.clone(), right.clone(), left_unit.to_string())
    } else {
        let left_scale = crate::math::exact_length_scale_to_meters(left_unit);
        let right_scale = crate::math::exact_length_scale_to_meters(right_unit);
        let (Some(left_scale), Some(right_scale)) = (left_scale, right_scale) else {
            return Err(failure(
                "UNIT_MISMATCH",
                "mixed addition or subtraction requires one verified conversion family; supported mixed units are mm, cm, m, and km",
            ));
        };
        (&left * &left_scale, &right * &right_scale, "m".to_string())
    };
    ExpressionParser::check(&left_value)?;
    ExpressionParser::check(&right_value)?;
    let result = if operation == "+" {
        &left_value + &right_value
    } else {
        &left_value - &right_value
    };
    ExpressionParser::check(&result)?;

    let mut steps = Vec::new();
    if left_unit != right_unit {
        steps.push(format!(
            "{} {} = {} m",
            rational_text(&left),
            left_unit,
            rational_text(&left_value)
        ));
        steps.push(format!(
            "{} {} = {} m",
            rational_text(&right),
            right_unit,
            rational_text(&right_value)
        ));
    }
    steps.push(format!(
        "{} {} {} {} {} = {} {}",
        rational_text(&left_value),
        unit,
        operation,
        rational_text(&right_value),
        unit,
        rational_text(&result),
        unit
    ));
    Ok(Some(Calculation {
        expression: original.into(),
        exact_value: format!("{} {}", rational_text(&result), unit),
        steps,
    }))
}

fn exact_rational(expression: &str) -> Result<BigRational> {
    let calculation = calculate(expression)?;
    BigRational::from_str(&calculation.exact_value).map_err(|_| {
        failure(
            "ARITHMETIC_INTERNAL",
            "exact scalar result could not be read as a rational number",
        )
    })
}

/// Convert a canonical result in the existing exact SI length family.
pub(crate) fn convert_exact_length(prior: &Calculation, target: &str) -> Result<Calculation> {
    let invalid = || {
        failure(
            "LENGTH_UNIT_REQUIRED",
            "換算には mm、cm、m、km の長さが必要です。",
        )
    };
    let (number, unit) = prior.exact_value.rsplit_once(' ').ok_or_else(invalid)?;
    let source_scale = crate::math::exact_length_scale_to_meters(unit).ok_or_else(invalid)?;
    let target_scale = crate::math::exact_length_scale_to_meters(target).ok_or_else(invalid)?;
    let value = BigRational::from_str(number).map_err(|_| invalid())?;
    if rational_text(&value) != number {
        return Err(invalid());
    }
    ExpressionParser::check(&value)?;
    let factor = source_scale / target_scale;
    let converted = value * &factor;
    ExpressionParser::check(&converted)?;
    let factor = rational_text(&factor);
    let exact_value = format!("{} {target}", rational_text(&converted));
    Ok(Calculation {
        expression: format!("{} を {target} に換算", prior.exact_value),
        steps: vec![
            format!("1 {unit} = {factor} {target}"),
            format!("{number} × {factor} = {exact_value}"),
        ],
        exact_value,
    })
}

/// Scale a verified retained scalar or exact SI length without reinterpreting
/// its source expression. The caller retains that source as a dependency.
pub(crate) fn scale_previous_calculation(
    value: &Calculation,
    numerator: i64,
    denominator: u64,
) -> Result<Calculation> {
    if denominator == 0 {
        return Err(failure(
            "DIVISION_BY_ZERO",
            "倍率の分母はゼロにできません。",
        ));
    }

    let (number, unit) = match value.exact_value.rsplit_once(' ') {
        Some((number, unit)) => {
            if crate::math::exact_length_scale_to_meters(unit).is_none() {
                return Err(failure(
                    "CALCULATION_SCALE_UNIT_UNSUPPORTED",
                    "倍率を適用できる長さの単位は mm、cm、m、km です。",
                ));
            }
            (number, Some(unit))
        }
        None => (value.exact_value.as_str(), None),
    };
    let prior = BigRational::from_str(number)
        .ok()
        .filter(|prior| rational_text(prior) == number)
        .ok_or_else(|| {
            failure(
                "CALCULATION_SCALE_VALUE_INVALID",
                "前の計算結果から正確な数値を読み取れません。",
            )
        })?;
    ExpressionParser::check(&prior)?;
    let factor = BigRational::new(BigInt::from(numerator), BigInt::from(denominator));
    let scaled = prior * &factor;
    ExpressionParser::check(&scaled)?;

    let mut exact_value = rational_text(&scaled);
    if let Some(unit) = unit {
        exact_value.push(' ');
        exact_value.push_str(unit);
    }
    let expression = format!("({}) × ({})", value.exact_value, rational_text(&factor));
    Ok(Calculation {
        steps: vec![format!("{expression} = {exact_value}")],
        expression,
        exact_value,
    })
}

/// Return a new exact result after replacing one literal operand in a saved
/// binary calculation. Unit-bearing corrections are restricted to addition
/// and subtraction; the caller retains the prior result as a dependency.
pub fn correct_binary_operand(
    prior: &Calculation,
    operand_index: usize,
    replacement: &str,
) -> Result<Calculation> {
    static OPERANDS: OnceLock<Regex> = OnceLock::new();
    static REPLACEMENT: OnceLock<Regex> = OnceLock::new();
    let operands = OPERANDS.get_or_init(|| {
        Regex::new(r"^\s*([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})?\s*(\*\*|[-+*/%^])\s*([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})?\s*$")
            .expect("binary operand expression pattern is static")
    });
    let replacement_pattern = REPLACEMENT.get_or_init(|| {
        Regex::new(r"^\s*([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)\s*([A-Za-zμµΩ°%][A-Za-z0-9μµΩ°%*/^._-]{0,63})?\s*$")
            .expect("operand replacement pattern is static")
    });
    if operand_index > 1 {
        return Err(failure(
            "CORRECTION_TARGET_INVALID",
            "a binary calculation has only operand 1 and operand 2",
        ));
    }
    let verified_prior = calculate(&prior.expression)?;
    if verified_prior.exact_value != prior.exact_value {
        return Err(failure(
            "CORRECTION_SOURCE_MISMATCH",
            "saved result value does not match its original expression",
        ));
    }
    let normalized_expression: String = prior.expression.nfkc().collect();
    let Some(captures) = operands.captures(&normalized_expression) else {
        return Err(failure(
            "CORRECTION_UNSUPPORTED",
            "only a saved binary literal arithmetic expression can be corrected",
        ));
    };
    let normalized_replacement: String = replacement.nfkc().collect();
    let Some(new) = replacement_pattern.captures(&normalized_replacement) else {
        return Err(failure(
            "CORRECTION_REPLACEMENT_INVALID",
            "replacement must be one exact numeric literal with an optional explicit unit",
        ));
    };
    let prior_left = captures[1].to_string();
    let prior_left_unit = captures.get(2).map(|value| value.as_str());
    let operation = captures[3].to_string();
    let prior_right = captures[4].to_string();
    let prior_right_unit = captures.get(5).map(|value| value.as_str());
    let new_value = new[1].to_string();
    let supplied_unit = new.get(2).map(|value| value.as_str());
    let target_prior_unit = if operand_index == 0 {
        prior_left_unit
    } else {
        prior_right_unit
    };
    let new_unit = if operation == "+" || operation == "-" {
        match (target_prior_unit, supplied_unit) {
            (None, Some(_)) => {
                return Err(failure(
                    "UNIT_MISMATCH",
                    "a unit cannot be added to a previously unitless operand during correction",
                ));
            }
            (Some(prior_unit), None) => Some(prior_unit.to_string()),
            (_, Some(supplied)) => Some(supplied.to_string()),
            (None, None) => None,
        }
    } else {
        if prior_left_unit.is_some() || prior_right_unit.is_some() || supplied_unit.is_some() {
            return Err(failure(
                "UNIT_OPERATION_UNSUPPORTED",
                "unit-bearing multiplication, division, remainder and power corrections are unsupported",
            ));
        }
        None
    };
    let left = if operand_index == 0 {
        (new_value.clone(), new_unit.clone())
    } else {
        (prior_left, prior_left_unit.map(str::to_string))
    };
    let right = if operand_index == 1 {
        (new_value, new_unit)
    } else {
        (prior_right, prior_right_unit.map(str::to_string))
    };
    let format_quantity = |value: &str, unit: Option<String>| match unit {
        Some(unit) => format!("{value} {unit}"),
        None => value.to_string(),
    };
    let expression = format!(
        "{} {} {}",
        format_quantity(&left.0, left.1),
        operation,
        format_quantity(&right.0, right.1)
    );
    calculate(&expression)
}

pub fn rational_text(value: &BigRational) -> String {
    if value.is_integer() {
        value.to_integer().to_string()
    } else {
        format!("{}/{}", value.numer(), value.denom())
    }
}

struct ExpressionParser<'a> {
    text: &'a [u8],
    at: usize,
    operations: usize,
    steps: Vec<String>,
}
impl ExpressionParser<'_> {
    fn space(&mut self) {
        while self.text.get(self.at).is_some_and(u8::is_ascii_whitespace) {
            self.at += 1;
        }
    }
    fn take(&mut self, ch: u8) -> bool {
        self.space();
        if self.text.get(self.at) == Some(&ch) {
            self.at += 1;
            true
        } else {
            false
        }
    }
    fn check(value: &BigRational) -> Result<()> {
        if value.numer().bits() > MAX_INTEGER_BITS || value.denom().bits() > MAX_INTEGER_BITS {
            return Err(failure(
                "ARITHMETIC_LIMIT",
                "rational exceeds the 32768-bit admission envelope",
            ));
        }
        Ok(())
    }
    fn record(
        &mut self,
        lhs: &BigRational,
        op: &str,
        rhs: &BigRational,
        value: &BigRational,
    ) -> Result<()> {
        self.operations += 1;
        if self.operations > MAX_OPERATIONS {
            return Err(failure("ARITHMETIC_LIMIT", "operation budget exceeded"));
        }
        Self::check(value)?;
        self.steps.push(format!(
            "{} {} {} = {}",
            rational_text(lhs),
            op,
            rational_text(rhs),
            rational_text(value)
        ));
        Ok(())
    }
    fn expression(&mut self, depth: usize) -> Result<BigRational> {
        let mut value = self.term(depth)?;
        loop {
            let op = if self.take(b'+') {
                "+"
            } else if self.take(b'-') {
                "-"
            } else {
                break;
            };
            let rhs = self.term(depth)?;
            let next = if op == "+" {
                &value + &rhs
            } else {
                &value - &rhs
            };
            self.record(&value, op, &rhs, &next)?;
            value = next;
        }
        Ok(value)
    }
    fn term(&mut self, depth: usize) -> Result<BigRational> {
        let mut value = self.unary(depth)?;
        loop {
            self.space();
            let op = if self.text.get(self.at..self.at + 2) == Some(b"**") {
                break;
            } else if self.take(b'*') {
                "*"
            } else if self.take(b'/') {
                "/"
            } else if self.take(b'%') {
                "%"
            } else {
                break;
            };
            let rhs = self.unary(depth)?;
            if (op == "/" || op == "%") && rhs.is_zero() {
                return Err(failure("DIVISION_BY_ZERO", "zero divisor"));
            }
            let next = match op {
                "*" => &value * &rhs,
                "/" => &value / &rhs,
                _ => {
                    if !value.is_integer() || !rhs.is_integer() {
                        return Err(failure(
                            "INTEGER_REQUIRED",
                            "remainder requires integer operands",
                        ));
                    }
                    BigRational::from_integer(value.to_integer() % rhs.to_integer())
                }
            };
            self.record(&value, op, &rhs, &next)?;
            value = next;
        }
        Ok(value)
    }
    fn unary(&mut self, depth: usize) -> Result<BigRational> {
        if depth >= MAX_NESTING {
            return Err(failure("EXPRESSION_DEPTH", "expression nesting exceeds 64"));
        }
        if self.take(b'+') {
            self.unary(depth + 1)
        } else if self.take(b'-') {
            Ok(-self.unary(depth + 1)?)
        } else {
            self.power(depth + 1)
        }
    }
    fn power(&mut self, depth: usize) -> Result<BigRational> {
        let value = self.atom(depth)?;
        self.space();
        let has_power = if self.text.get(self.at..self.at + 2) == Some(b"**") {
            self.at += 2;
            true
        } else {
            self.take(b'^')
        };
        if !has_power {
            return Ok(value);
        }
        let rhs = self.unary(depth + 1)?;
        if !rhs.is_integer() || rhs.abs() > BigRational::from_integer(BigInt::from(1024)) {
            return Err(failure(
                "EXPONENT_LIMIT",
                "exponent must be an integer in -1024..1024",
            ));
        }
        if value.is_zero() && rhs <= BigRational::zero() {
            return Err(failure(
                "UNDEFINED_POWER",
                "zero to a nonpositive power is undefined",
            ));
        }
        let exponent: i32 = rhs
            .to_integer()
            .to_string()
            .parse()
            .map_err(|_| failure("EXPONENT_LIMIT", "invalid exponent"))?;
        let next = value.pow(exponent);
        self.record(&value, "^", &rhs, &next)?;
        Ok(next)
    }
    fn atom(&mut self, depth: usize) -> Result<BigRational> {
        if self.take(b'(') {
            let value = self.expression(depth + 1)?;
            if !self.take(b')') {
                return Err(failure("INVALID_EXPRESSION", "missing closing parenthesis"));
            }
            return Ok(value);
        }
        self.space();
        let start = self.at;
        let mut digits = 0usize;
        while self.text.get(self.at).is_some_and(u8::is_ascii_digit) {
            self.at += 1;
            digits += 1;
        }
        let mut decimals = 0usize;
        if self.text.get(self.at) == Some(&b'.') {
            self.at += 1;
            while self.text.get(self.at).is_some_and(u8::is_ascii_digit) {
                self.at += 1;
                digits += 1;
                decimals += 1;
            }
        }
        if digits == 0 {
            return Err(failure(
                "INVALID_EXPRESSION",
                format!("number expected at byte {start}"),
            ));
        }
        if digits > MAX_NUMBER_DIGITS {
            return Err(failure("NUMBER_LIMIT", "number exceeds 1024 digits"));
        }
        let body = std::str::from_utf8(&self.text[start..self.at])
            .map_err(|_| failure("INVALID_EXPRESSION", "invalid number encoding"))?;
        let numerator = BigInt::parse_bytes(body.replace('.', "").as_bytes(), 10)
            .ok_or_else(|| failure("INVALID_EXPRESSION", "invalid number"))?;
        let mut value = BigRational::new(numerator, BigInt::from(10).pow(decimals as u32));
        if matches!(self.text.get(self.at), Some(b'e' | b'E')) {
            self.at += 1;
            let exp_start = self.at;
            if matches!(self.text.get(self.at), Some(b'+' | b'-')) {
                self.at += 1;
            }
            let exp_digits = self.at;
            while self.text.get(self.at).is_some_and(u8::is_ascii_digit) {
                self.at += 1;
            }
            if self.at == exp_digits || self.at - exp_digits > 4 {
                return Err(failure("EXPONENT_LIMIT", "invalid decimal exponent"));
            }
            let exponent: i32 = std::str::from_utf8(&self.text[exp_start..self.at])
                .unwrap_or("")
                .parse()
                .map_err(|_| failure("EXPONENT_LIMIT", "invalid decimal exponent"))?;
            if exponent.unsigned_abs() > 1024 {
                return Err(failure("EXPONENT_LIMIT", "decimal exponent exceeds 1024"));
            }
            let factor = BigRational::from_integer(BigInt::from(10).pow(exponent.unsigned_abs()));
            value = if exponent >= 0 {
                value * factor
            } else {
                value / factor
            };
        }
        Self::check(&value)?;
        Ok(value)
    }
}

/// The inherited character n-gram implementation choice is explicit. Source
/// text is preserved by the input bundle; NFKC applies only to this LM view.
#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct SequenceModel {
    pub version: String,
    pub order: usize,
    pub smoothing: u64,
    pub vocabulary: BTreeSet<String>,
    pub counts: BTreeMap<String, BTreeMap<String, u64>>,
    pub document_count: u64,
}
impl Default for SequenceModel {
    fn default() -> Self {
        Self {
            version: "inherited-char-ngram-v1".into(),
            order: 3,
            smoothing: 1,
            vocabulary: BTreeSet::from([EOS.into(), UNK.into()]),
            counts: BTreeMap::new(),
            document_count: 0,
        }
    }
}

pub const LOSSLESS_TOKEN_ADAPTER: &str = "literal-raw-byte-fallback-v1";
/// Disjoint literal bytes and known Unicode scalar tokens make the projection
/// reversible even for invalid UTF-8. EOS is a model symbol, never a raw byte.
#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "SCREAMING_SNAKE_CASE")]
pub enum LosslessToken {
    KnownChar { symbol: String },
    LiteralByte { value: u8 },
    End,
}
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct LosslessTokenProjection {
    pub version: String,
    pub raw_sha256: String,
    pub tokens: Vec<LosslessToken>,
}
impl LosslessTokenProjection {
    pub fn recover_bytes(&self) -> Result<Vec<u8>> {
        if self.version != LOSSLESS_TOKEN_ADAPTER {
            return Err(failure(
                "TOKEN_ADAPTER_VERSION",
                "unsupported lossless token projection",
            ));
        }
        let mut bytes = Vec::new();
        for token in &self.tokens {
            match token {
                LosslessToken::KnownChar { symbol } if symbol.chars().count() == 1 => {
                    bytes.extend_from_slice(symbol.as_bytes())
                }
                LosslessToken::LiteralByte { value } => bytes.push(*value),
                _ => {
                    return Err(failure(
                        "INVALID_LITERAL_TOKEN",
                        "raw projection contains an invalid character or EOS",
                    ));
                }
            }
        }
        if minidora_domain::digest(&bytes) != self.raw_sha256 {
            return Err(failure(
                "TOKEN_PROJECTION_INTEGRITY",
                "literal token reconstruction digest mismatch",
            ));
        }
        Ok(bytes)
    }
}
#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct ModelEmission {
    pub text: String,
    pub model_revision: String,
    /// Absent when the core supplied one surface; no probability comparison was needed.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sequence_probability: Option<String>,
    /// Multiple Core-approved surfaces are retained so recovery can reproduce
    /// the exact selection. Absent on legacy and singleton emissions.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub authorized_surfaces: Option<Vec<String>>,
    pub token_count: usize,
    pub objective: String,
    pub decoder_version: String,
    pub context_hashes: Vec<String>,
    pub lossless_projection: LosslessTokenProjection,
}

/// A construction-only semantic purpose. This typed API is not a natural
/// language parser and does not verify the truth of supplied content.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "SCREAMING_SNAKE_CASE")]
pub enum MeaningCompositionPurpose {
    Explain,
    Compare,
    ShortComposition,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(rename_all = "SCREAMING_SNAKE_CASE")]
pub enum MeaningRole {
    Opening,
    Claim,
    Evidence,
    Rule,
    Detail,
    Example,
    SubjectA,
    SubjectB,
    Commonality,
    Difference,
    Body,
    Conclusion,
    Limitation,
}

pub use minidora_domain::MeaningCompositionFormat;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "SCREAMING_SNAKE_CASE")]
pub enum MeaningCompositionStyle {
    Neutral,
    Concise,
}

/// Caller-provided, already typed semantic material. `evidence_ids` are
/// provenance labels only; this construction API does not resolve or verify
/// them. `dependencies` constrain sequence order inside this request.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct TypedMeaningUnit {
    pub id: String,
    pub role: MeaningRole,
    pub text: String,
    #[serde(default)]
    pub evidence_ids: Vec<String>,
    #[serde(default)]
    pub dependencies: Vec<String>,
}

/// Direct typed input to Core's bounded non-neural meaning composer.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningCompositionRequest {
    pub purpose: MeaningCompositionPurpose,
    pub format: MeaningCompositionFormat,
    pub style: MeaningCompositionStyle,
    pub units: Vec<TypedMeaningUnit>,
    /// Explicit prior emitted unit IDs, constrained to a prefix of this output.
    #[serde(default)]
    pub prior_sequence: Vec<String>,
    pub max_output_bytes: usize,
    pub max_tokens: usize,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningCompositionStep {
    pub unit_id: String,
    pub role: MeaningRole,
    pub evidence_ids: Vec<String>,
    pub connector: String,
    pub admissible_continuations: Vec<MeaningContinuationOption>,
    /// Exact probability under the finite next-token support for this step.
    pub selected_probability: String,
    pub context_state_sha256: String,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningContinuationOption {
    pub unit_id: String,
    pub connector: String,
}

/// Actual text assembled by Core from typed semantic units, role-conditioned
/// connective tokens, and a bounded sequence objective.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningCompositionReport {
    pub purpose: MeaningCompositionPurpose,
    pub format: MeaningCompositionFormat,
    pub style: MeaningCompositionStyle,
    pub text: String,
    pub steps: Vec<MeaningCompositionStep>,
    pub required_unit_ids: Vec<String>,
    pub evidence_ids: Vec<String>,
    pub context_state_sha256: String,
    pub token_space_version: String,
    pub conditional_distribution_version: String,
    pub model_revision: String,
    pub model_training_lineage: String,
    pub training_corpus_revision: String,
    pub transform_version: String,
    pub transform_order: usize,
    pub transform_smoothing: u64,
    pub model_document_count: u64,
    pub model_vocabulary_size: usize,
    pub model_context_count: usize,
    pub model_transition_count: usize,
    pub sequence_token_count: usize,
    pub literal_fallback_version: String,
    pub composition_grammar_version: String,
    pub objective: String,
    pub decoder_version: String,
    pub tie_policy: String,
    /// Supplied propositions and evidence references were not independently
    /// verified by this compositional API.
    pub guarantee: Guarantee,
    pub factual_status: String,
}

/// A Core-authored finite grammar. Literal fields carry typed semantic values;
/// choices contain only local lexical or connective realizations, never full
/// response candidates.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "SCREAMING_SNAKE_CASE", deny_unknown_fields)]
pub enum MeaningGrammarFragment {
    /// An indivisible semantic value whose original bytes must be retained.
    ExactField {
        value: String,
    },
    Literal {
        value: String,
    },
    Choice {
        slot: String,
        alternatives: Vec<String>,
    },
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGrammarUnit {
    pub id: String,
    pub role: MeaningRole,
    pub evidence_ids: Vec<String>,
    pub dependencies: Vec<String>,
    /// Digest of the Core-owned typed meaning and its proof boundary.
    pub semantic_sha256: String,
    pub fragments: Vec<MeaningGrammarFragment>,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGenerationRequest {
    pub purpose: MeaningCompositionPurpose,
    pub format: MeaningCompositionFormat,
    pub style: MeaningCompositionStyle,
    pub units: Vec<MeaningGrammarUnit>,
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub locale: String,
    pub max_output_bytes: usize,
    pub max_tokens: usize,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGenerationUnitTrace {
    pub unit_id: String,
    pub role: MeaningRole,
    pub evidence_ids: Vec<String>,
    pub dependencies: Vec<String>,
    pub semantic_sha256: String,
    pub surface_sha256: String,
    pub text: String,
    pub byte_start: usize,
    pub byte_end: usize,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGenerationDistributionEntry {
    pub token: String,
    pub probability: String,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGenerationTokenStep {
    pub unit_id: String,
    pub fragment_index: usize,
    pub token: String,
    pub admissible_tokens: Vec<String>,
    pub distribution: Vec<MeaningGenerationDistributionEntry>,
    pub selected_probability: String,
    pub context_state_sha256: String,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct MeaningGenerationReport {
    pub schema: String,
    pub text: String,
    pub units: Vec<MeaningGenerationUnitTrace>,
    pub required_unit_ids: Vec<String>,
    pub evidence_ids: Vec<String>,
    pub token_steps: Vec<MeaningGenerationTokenStep>,
    pub context_state_sha256: String,
    pub token_space_version: String,
    pub conditional_distribution_version: String,
    pub model_revision: String,
    pub model_artifact_ref: Option<String>,
    pub model_training_lineage: String,
    pub training_corpus_revision: String,
    pub transform_version: String,
    pub transform_order: usize,
    pub transform_smoothing: u64,
    pub model_document_count: u64,
    pub model_vocabulary_size: usize,
    pub model_context_count: usize,
    pub model_transition_count: usize,
    pub sequence_token_count: usize,
    pub decoder_token_count: usize,
    pub lossless_projection: LosslessTokenProjection,
    pub grammar_version: String,
    pub objective: String,
    pub decoder_version: String,
    pub seed: Option<u64>,
    pub tie_policy: String,
    pub stop_reason: String,
    pub semantic_round_trip_sha256: String,
    pub max_output_bytes: usize,
    pub max_tokens: usize,
}

pub struct MeaningGenerationOutput {
    pub model: SequenceModel,
    pub emission: ModelEmission,
    pub report: MeaningGenerationReport,
}

const MEANING_CONTEXT_VERSION: &str = "typed-meaning-context-v1";
const MEANING_GRAMMAR_VERSION: &str = "typed-role-single-sentence-boundary-v1";
const MEANING_DISTRIBUTION_VERSION: &str = "exact-rational-support-backoff-char-trie-v2";
const MEANING_DECODER_VERSION: &str = "finite-role-trie-exact-v1";
const MEANING_GENERATION_SCHEMA: &str = "core-meaning-generation-v1";
const MEANING_GENERATION_GRAMMAR_VERSION: &str = "core-typed-meaning-fragment-grammar-v1";
const MEANING_GENERATION_DECODER_VERSION: &str = "grammar-state-sequence-objective-char-eos-v1";
const MAX_MEANING_UNITS: usize = 16;
const MAX_MEANING_UNIT_BYTES: usize = 384;
const MAX_MEANING_INPUT_BYTES: usize = 8192;
const MAX_MEANING_OUTPUT_BYTES: usize = 8192;
const MAX_MEANING_TOKENS: usize = 8192;

#[derive(Clone)]
struct MeaningCandidate {
    unit_index: usize,
    connector: String,
    segment: String,
}

fn valid_meaning_id(value: &str, max_length: usize) -> bool {
    !value.is_empty()
        && value.len() <= max_length
        && value
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'_' | b'-' | b':'))
}

fn role_rank(purpose: MeaningCompositionPurpose, role: MeaningRole) -> usize {
    use MeaningCompositionPurpose::{Compare, Explain, ShortComposition};
    use MeaningRole::{
        Body, Claim, Commonality, Conclusion, Detail, Difference, Evidence, Example, Limitation,
        Opening, Rule, SubjectA, SubjectB,
    };
    match purpose {
        Explain => match role {
            Opening => 0,
            Claim => 1,
            Evidence | Rule | Example => 2,
            Detail => 3,
            Conclusion => 4,
            Limitation => 5,
            _ => usize::MAX,
        },
        Compare => match role {
            Opening => 0,
            SubjectA => 1,
            SubjectB => 2,
            Commonality | Difference => 3,
            Evidence | Example => 4,
            Conclusion => 5,
            Limitation => 6,
            _ => usize::MAX,
        },
        ShortComposition => match role {
            Opening => 0,
            Body => 1,
            Detail | Evidence | Example => 2,
            Conclusion => 3,
            Limitation => 4,
            _ => usize::MAX,
        },
    }
}

fn validate_meaning_request(
    request: &MeaningCompositionRequest,
) -> Result<BTreeMap<String, usize>> {
    if request.units.is_empty() || request.units.len() > MAX_MEANING_UNITS {
        return Err(failure(
            "MEANING_UNIT_LIMIT",
            "typed meaning composition requires one to sixteen semantic units",
        ));
    }
    if request.max_output_bytes == 0
        || request.max_output_bytes > MAX_MEANING_OUTPUT_BYTES
        || request.max_tokens == 0
        || request.max_tokens > MAX_MEANING_TOKENS
    {
        return Err(failure(
            "MEANING_BUDGET",
            "output byte and token budgets must each be in 1..=8192",
        ));
    }

    let mut by_id = BTreeMap::new();
    let mut input_bytes = 0usize;
    let mut role_counts = BTreeMap::<MeaningRole, usize>::new();
    for (index, unit) in request.units.iter().enumerate() {
        if !valid_meaning_id(&unit.id, 64) || by_id.insert(unit.id.clone(), index).is_some() {
            return Err(failure(
                "MEANING_UNIT_ID",
                "unit IDs must be unique bounded ASCII identifiers",
            ));
        }
        let rank = role_rank(request.purpose, unit.role);
        if rank == usize::MAX {
            return Err(failure(
                "MEANING_ROLE_PURPOSE_MISMATCH",
                format!(
                    "role {:?} is not admitted for {:?}",
                    unit.role, request.purpose
                ),
            ));
        }
        *role_counts.entry(unit.role).or_default() += 1;
        if unit.text.is_empty()
            || unit.text.len() > MAX_MEANING_UNIT_BYTES
            || unit.text.trim() != unit.text
            || unit.text.chars().any(char::is_control)
        {
            return Err(failure(
                "MEANING_UNIT_TEXT",
                "each semantic unit must be non-empty, trimmed, control-free, and at most 384 bytes",
            ));
        }
        let terminals = unit
            .text
            .chars()
            .filter(|ch| matches!(ch, '。' | '！' | '？' | '.' | '!' | '?'))
            .count();
        if terminals != 1
            || !unit
                .text
                .chars()
                .last()
                .is_some_and(|ch| matches!(ch, '。' | '！' | '？' | '.' | '!' | '?'))
        {
            return Err(failure(
                "MEANING_UNIT_SENTENCE",
                "each semantic unit must contain one sentence ending at its final character",
            ));
        }
        input_bytes = input_bytes
            .checked_add(unit.text.len())
            .ok_or_else(|| failure("MEANING_INPUT_LIMIT", "semantic input byte count overflow"))?;
        if unit.evidence_ids.len() > 16
            || unit
                .evidence_ids
                .iter()
                .any(|id| !valid_meaning_id(id, 128))
        {
            return Err(failure(
                "MEANING_EVIDENCE_ID",
                "evidence labels must be bounded ASCII identifiers",
            ));
        }
        let evidence_set: BTreeSet<_> = unit.evidence_ids.iter().collect();
        if evidence_set.len() != unit.evidence_ids.len() {
            return Err(failure(
                "MEANING_EVIDENCE_ID",
                "evidence labels within one unit must be unique",
            ));
        }
        if unit.dependencies.len() > MAX_MEANING_UNITS
            || unit
                .dependencies
                .iter()
                .any(|dependency| !valid_meaning_id(dependency, 64) || dependency == &unit.id)
        {
            return Err(failure(
                "MEANING_DEPENDENCY",
                "dependencies must be distinct bounded unit IDs and cannot reference self",
            ));
        }
        let dependency_set: BTreeSet<_> = unit.dependencies.iter().collect();
        if dependency_set.len() != unit.dependencies.len() {
            return Err(failure(
                "MEANING_DEPENDENCY",
                "dependencies within one unit must be unique",
            ));
        }
    }
    if input_bytes > MAX_MEANING_INPUT_BYTES {
        return Err(failure(
            "MEANING_INPUT_LIMIT",
            "typed semantic text exceeds the 8192-byte input envelope",
        ));
    }
    for unit in &request.units {
        for dependency in &unit.dependencies {
            let Some(&dependency_index) = by_id.get(dependency) else {
                return Err(failure(
                    "MEANING_DEPENDENCY",
                    format!(
                        "unit {} references unknown dependency {dependency}",
                        unit.id
                    ),
                ));
            };
            if role_rank(request.purpose, request.units[dependency_index].role)
                > role_rank(request.purpose, unit.role)
            {
                return Err(failure(
                    "MEANING_ORDER_CONFLICT",
                    "a unit cannot depend on a later semantic-role stage",
                ));
            }
        }
    }

    use MeaningCompositionPurpose::{Compare, Explain, ShortComposition};
    use MeaningRole::{Body, Claim, Commonality, Difference, Evidence, Rule, SubjectA, SubjectB};
    let covers_purpose = match request.purpose {
        Explain => {
            role_counts.get(&Claim).copied().unwrap_or(0) > 0
                && (role_counts.get(&Evidence).copied().unwrap_or(0) > 0
                    || role_counts.get(&Rule).copied().unwrap_or(0) > 0)
        }
        Compare => {
            role_counts.get(&SubjectA).copied().unwrap_or(0) > 0
                && role_counts.get(&SubjectB).copied().unwrap_or(0) > 0
                && (role_counts.get(&Commonality).copied().unwrap_or(0) > 0
                    || role_counts.get(&Difference).copied().unwrap_or(0) > 0)
        }
        ShortComposition => role_counts.get(&Body).copied().unwrap_or(0) > 0,
    };
    if !covers_purpose {
        return Err(failure(
            "MEANING_ROLE_COVERAGE",
            "typed roles do not contain the minimum semantic structure for the requested purpose",
        ));
    }

    if request.prior_sequence.len() > request.units.len() {
        return Err(failure(
            "MEANING_PRIOR_SEQUENCE",
            "prior sequence cannot exceed the supplied unit set",
        ));
    }
    let mut prior_seen = BTreeSet::new();
    let mut prior_rank = None;
    for id in &request.prior_sequence {
        let Some(&index) = by_id.get(id) else {
            return Err(failure(
                "MEANING_PRIOR_SEQUENCE",
                format!("prior sequence references unknown unit {id}"),
            ));
        };
        if !prior_seen.insert(id) {
            return Err(failure(
                "MEANING_PRIOR_SEQUENCE",
                "prior sequence unit IDs must be unique",
            ));
        }
        let rank = role_rank(request.purpose, request.units[index].role);
        if prior_rank.is_some_and(|previous| rank < previous) {
            return Err(failure(
                "MEANING_PRIOR_SEQUENCE",
                "prior sequence conflicts with the semantic-role ordering",
            ));
        }
        if request.units[index]
            .dependencies
            .iter()
            .any(|dependency| !prior_seen.contains(dependency))
        {
            return Err(failure(
                "MEANING_PRIOR_SEQUENCE",
                "prior sequence must emit every dependency before its dependent unit",
            ));
        }
        prior_rank = Some(rank);
    }
    Ok(by_id)
}

fn meaning_connectors(
    role: MeaningRole,
    style: MeaningCompositionStyle,
    locale: &str,
) -> &'static [&'static str] {
    use MeaningRole::{
        Body, Claim, Commonality, Conclusion, Detail, Difference, Evidence, Example, Limitation,
        Opening, Rule, SubjectA, SubjectB,
    };
    if matches!(locale, "en" | "en-US") {
        return match (style, role) {
            (MeaningCompositionStyle::Concise, Opening) => &["First, ", "To begin, "],
            (MeaningCompositionStyle::Concise, Claim) => &["In short, ", "The key point is: "],
            (MeaningCompositionStyle::Concise, Evidence) => {
                &[" Evidence: ", " Supporting record: "]
            }
            (MeaningCompositionStyle::Concise, Rule) => &[" Rule used: ", " Under the rule: "],
            (MeaningCompositionStyle::Concise, Detail) => &[" More specifically, ", " In detail, "],
            (MeaningCompositionStyle::Concise, Example) => &[" For example, ", " For instance, "],
            (MeaningCompositionStyle::Concise, SubjectA) => &["First, ", "To start, "],
            (MeaningCompositionStyle::Concise, SubjectB) => {
                &["By contrast, ", "On the other hand, "]
            }
            (MeaningCompositionStyle::Concise, Commonality) => &["Likewise, ", "Similarly, "],
            (MeaningCompositionStyle::Concise, Difference) => {
                &["The difference is: ", "By comparison, "]
            }
            (MeaningCompositionStyle::Concise, Body) => &["Also, ", "In addition, "],
            (MeaningCompositionStyle::Concise, Conclusion) => &["In summary, ", "To sum up, "],
            (MeaningCompositionStyle::Concise, Limitation) => &[" Scope: ", " Limit: "],
            (MeaningCompositionStyle::Neutral, Opening) => &["To start, ", "First, "],
            (MeaningCompositionStyle::Neutral, Claim) => &["The main point is: ", "In short, "],
            (MeaningCompositionStyle::Neutral, Evidence) => {
                &[" Evidence: ", " Supporting record: "]
            }
            (MeaningCompositionStyle::Neutral, Rule) => {
                &["The rule used is: ", "Under the saved rule: "]
            }
            (MeaningCompositionStyle::Neutral, Detail) => &["More specifically, ", "In detail, "],
            (MeaningCompositionStyle::Neutral, Example) => &["For example, ", "For instance, "],
            (MeaningCompositionStyle::Neutral, SubjectA) => &["First, ", "To begin, "],
            (MeaningCompositionStyle::Neutral, SubjectB) => {
                &["By contrast, ", "On the other hand, "]
            }
            (MeaningCompositionStyle::Neutral, Commonality) => &["Likewise, ", "Similarly, "],
            (MeaningCompositionStyle::Neutral, Difference) => {
                &["The difference is: ", "By comparison, "]
            }
            (MeaningCompositionStyle::Neutral, Body) => &["Also, ", "Furthermore, "],
            (MeaningCompositionStyle::Neutral, Conclusion) => &["In short, ", "To sum up, "],
            (MeaningCompositionStyle::Neutral, Limitation) => &[" Scope: ", " Limit: "],
        };
    }
    match (style, role) {
        (MeaningCompositionStyle::Concise, Opening) => &["まず、"],
        (MeaningCompositionStyle::Concise, Claim) => &["要点として、"],
        (MeaningCompositionStyle::Concise, Evidence) => &["根拠として、"],
        (MeaningCompositionStyle::Concise, Rule) => &["規則上、"],
        (MeaningCompositionStyle::Concise, Detail) => &["具体的には、"],
        (MeaningCompositionStyle::Concise, Example) => &["例えば、"],
        (MeaningCompositionStyle::Concise, SubjectA) => &["まず、"],
        (MeaningCompositionStyle::Concise, SubjectB) => &["一方、"],
        (MeaningCompositionStyle::Concise, Commonality) => &["同じく、"],
        (MeaningCompositionStyle::Concise, Difference) => &["比較では、"],
        (MeaningCompositionStyle::Concise, Body) => &["また、"],
        (MeaningCompositionStyle::Concise, Conclusion) => &["まとめると、"],
        (MeaningCompositionStyle::Concise, Limitation) => &["なお、"],
        (MeaningCompositionStyle::Neutral, Opening) => &["はじめに、", "まず、"],
        (MeaningCompositionStyle::Neutral, Claim) => &["要点として、", "主張として、"],
        (MeaningCompositionStyle::Neutral, Evidence) => &["根拠として、", "資料からは、"],
        (MeaningCompositionStyle::Neutral, Rule) => &["規則に照らすと、", "規則を適用すると、"],
        (MeaningCompositionStyle::Neutral, Detail) => &["詳しく見ると、", "具体的には、"],
        (MeaningCompositionStyle::Neutral, Example) => &["例えば、", "例として、"],
        (MeaningCompositionStyle::Neutral, SubjectA) => &["まず、", "はじめに、"],
        (MeaningCompositionStyle::Neutral, SubjectB) => &["一方、", "これに対して、"],
        (MeaningCompositionStyle::Neutral, Commonality) => &["同じく、", "共通して、"],
        (MeaningCompositionStyle::Neutral, Difference) => {
            &["この比較では、", "比較に目を向けると、"]
        }
        (MeaningCompositionStyle::Neutral, Body) => &["また、", "さらに、"],
        (MeaningCompositionStyle::Neutral, Conclusion) => &["まとめると、", "全体をまとめると、"],
        (MeaningCompositionStyle::Neutral, Limitation) => &["なお、", "ただし、"],
    }
}

fn meaning_role_sequence(request: &MeaningCompositionRequest) -> Vec<MeaningRole> {
    request.units.iter().map(|unit| unit.role).collect()
}

fn meaning_next_token_distribution(
    model: &SequenceModel,
    history: &[String],
    allowed: &BTreeSet<String>,
    deadline: Instant,
) -> Result<BTreeMap<String, BigRational>> {
    poll_model(deadline)?;
    if allowed.is_empty() {
        return Err(failure(
            "EMPTY_TOKEN_SUPPORT",
            "meaning decoder has no admissible next token",
        ));
    }
    let width = model.order - 1;
    let tail = &history[history.len().saturating_sub(width)..];
    let mut padded = vec![BOS.to_owned(); width.saturating_sub(tail.len())];
    padded.extend_from_slice(tail);
    let mut selected_counts = None;
    for length in (0..=width).rev() {
        let context = &padded[padded.len().saturating_sub(length)..];
        let key = serde_json::to_string(context)?;
        let counts = model.counts.get(&key);
        if allowed.iter().any(|token| {
            counts
                .and_then(|row| row.get(token))
                .is_some_and(|count| *count > 0)
        }) {
            selected_counts = counts;
            break;
        }
    }
    let mut total = BigInt::zero();
    for token in allowed {
        poll_model(deadline)?;
        total += BigInt::from(
            selected_counts
                .and_then(|counts| counts.get(token))
                .copied()
                .unwrap_or(0),
        );
    }
    let denominator = total + BigInt::from(model.smoothing) * BigInt::from(allowed.len());
    if denominator.is_zero() {
        return Err(failure(
            "EMPTY_TOKEN_SUPPORT",
            "meaning decoder's finite support has zero probability mass",
        ));
    }
    let mut distribution = BTreeMap::new();
    for token in allowed {
        poll_model(deadline)?;
        let count = selected_counts
            .and_then(|counts| counts.get(token))
            .copied()
            .unwrap_or(0);
        distribution.insert(
            token.clone(),
            BigRational::new(
                BigInt::from(count) + BigInt::from(model.smoothing),
                denominator.clone(),
            ),
        );
    }
    Ok(distribution)
}

struct MeaningChoiceWalk<'a> {
    model: &'a SequenceModel,
    sequences: &'a [Vec<String>],
    probabilities: &'a mut [Option<BigRational>],
    deadline: Instant,
}

impl MeaningChoiceWalk<'_> {
    fn visit(
        &mut self,
        active: &[usize],
        position: usize,
        history: &[String],
        mass: BigRational,
    ) -> Result<()> {
        poll_model(self.deadline)?;
        if active.len() == 1 && self.sequences[active[0]].len() == position {
            self.probabilities[active[0]] = Some(mass);
            return Ok(());
        }
        let allowed = active
            .iter()
            .filter_map(|index| self.sequences[*index].get(position).cloned())
            .collect::<BTreeSet<_>>();
        let distribution =
            meaning_next_token_distribution(self.model, history, &allowed, self.deadline)?;
        for token in allowed {
            let branch_mass = probability_product(
                mass.clone(),
                distribution
                    .get(&token)
                    .cloned()
                    .ok_or_else(|| failure("EMPTY_TOKEN_SUPPORT", "missing grammar probability"))?,
                self.deadline,
            )?;
            let matching = active
                .iter()
                .copied()
                .filter(|index| self.sequences[*index].get(position) == Some(&token))
                .collect::<Vec<_>>();
            let mut child_history = history.to_vec();
            child_history.extend(self.model.encode(&token));
            if child_history.len() > self.model.order.saturating_sub(1) {
                let remove = child_history.len() - self.model.order.saturating_sub(1);
                child_history.drain(..remove);
            }
            self.visit(&matching, position + 1, &child_history, branch_mass)?;
        }
        Ok(())
    }
}

fn meaning_choice_probabilities(
    model: &SequenceModel,
    history: &[String],
    alternatives: &[String],
    deadline: Instant,
) -> Result<Vec<BigRational>> {
    if alternatives.is_empty() {
        return Err(failure("EMPTY_TOKEN_SUPPORT", "no grammar choice remains"));
    }
    let sequences = alternatives
        .iter()
        .map(|alternative| {
            alternative
                .chars()
                .map(|ch| ch.to_string())
                .collect::<Vec<_>>()
        })
        .collect::<Vec<_>>();
    let mut probabilities = vec![None; sequences.len()];
    let mut walk = MeaningChoiceWalk {
        model,
        sequences: &sequences,
        probabilities: &mut probabilities,
        deadline,
    };
    walk.visit(
        &(0..sequences.len()).collect::<Vec<_>>(),
        0,
        history,
        BigRational::one(),
    )?;
    walk.probabilities
        .iter_mut()
        .map(|probability| {
            probability.take().ok_or_else(|| {
                failure(
                    "MEANING_GRAMMAR_CHOICE",
                    "a finite grammar alternative has no complete sequence probability",
                )
            })
        })
        .collect()
}

struct MeaningTrieWalk<'a> {
    model: &'a SequenceModel,
    sequences: &'a [Vec<String>],
    probabilities: &'a mut [Option<BigRational>],
    deadline: Instant,
}

impl MeaningTrieWalk<'_> {
    fn visit(
        &mut self,
        active: &[usize],
        position: usize,
        history: &[String],
        mass: BigRational,
    ) -> Result<()> {
        poll_model(self.deadline)?;
        let allowed = active
            .iter()
            .map(|index| self.sequences[*index][position].clone())
            .collect::<BTreeSet<_>>();
        let distribution =
            meaning_next_token_distribution(self.model, history, &allowed, self.deadline)?;
        for token in allowed {
            let branch_mass = probability_product(
                mass.clone(),
                distribution
                    .get(&token)
                    .cloned()
                    .ok_or_else(|| failure("EMPTY_TOKEN_SUPPORT", "missing trie probability"))?,
                self.deadline,
            )?;
            let matching = active
                .iter()
                .copied()
                .filter(|index| self.sequences[*index][position] == token)
                .collect::<Vec<_>>();
            if token == EOS {
                for index in matching {
                    self.probabilities[index] = Some(branch_mass.clone());
                }
            } else {
                let mut child_history = history.to_vec();
                child_history.push(token);
                if child_history.len() > self.model.order - 1 {
                    child_history.remove(0);
                }
                self.visit(&matching, position + 1, &child_history, branch_mass)?;
            }
        }
        Ok(())
    }
}

/// Return the exact probability of each finite candidate under a normalized
/// character-next-token distribution restricted at every trie node to tokens
/// that can still complete one of the supplied segments. EOS is an explicit
/// branch when a candidate ends at that node.
fn restricted_segment_probabilities(
    model: &SequenceModel,
    prefix: &str,
    candidates: &[String],
    deadline: Instant,
) -> Result<Vec<BigRational>> {
    if candidates.is_empty() {
        return Err(failure(
            "EMPTY_TOKEN_SUPPORT",
            "no semantically admissible continuation segment remains",
        ));
    }
    let mut unique = BTreeMap::<Vec<String>, usize>::new();
    let mut candidate_groups = Vec::with_capacity(candidates.len());
    for candidate in candidates {
        model_bytes(candidate.len())?;
        let mut tokens = model.encode(candidate);
        tokens.push(EOS.into());
        let group = if let Some(group) = unique.get(&tokens) {
            *group
        } else {
            let group = unique.len();
            unique.insert(tokens, group);
            group
        };
        candidate_groups.push(group);
    }
    let mut indexed_sequences = vec![None; unique.len()];
    for (tokens, group) in unique {
        indexed_sequences[group] = Some(tokens);
    }
    let sequences = indexed_sequences
        .into_iter()
        .map(|tokens| tokens.ok_or_else(|| failure("MODEL_CONTEXT", "invalid sequence trie")))
        .collect::<Result<Vec<_>>>()?;
    let mut group_probabilities = vec![None; sequences.len()];
    if model.encode(prefix).len() > MAX_MODEL_TOKENS {
        return Err(failure(
            "MODEL_RESOURCE_LIMIT",
            "composition context exceeds the model token envelope",
        ));
    }
    let mut trie = MeaningTrieWalk {
        model,
        sequences: &sequences,
        probabilities: &mut group_probabilities,
        deadline,
    };
    trie.visit(
        &(0..sequences.len()).collect::<Vec<_>>(),
        0,
        &model.encode(prefix),
        BigRational::one(),
    )?;
    let group_probabilities = group_probabilities
        .into_iter()
        .map(|probability| {
            probability.ok_or_else(|| {
                failure(
                    "EMPTY_TOKEN_SUPPORT",
                    "finite sequence decoder did not terminate a candidate",
                )
            })
        })
        .collect::<Result<Vec<_>>>()?;
    Ok(candidate_groups
        .into_iter()
        .map(|group| group_probabilities[group].clone())
        .collect())
}

/// Compose caller-supplied typed meaning units with a bounded, deterministic
/// non-neural sequence decoder. The exact unit text is retained; only unit
/// order and role-conditioned connective tokens are selected. This does not
/// parse user language, verify evidence labels, infer new factual claims, or
/// persist memory or content.
pub fn compose_typed_meaning(
    request: &MeaningCompositionRequest,
) -> Result<MeaningCompositionReport> {
    let deadline = model_deadline();
    validate_meaning_request(request)?;
    let role_sequence = meaning_role_sequence(request);
    let context_state_sha256 = identity(&(
        MEANING_CONTEXT_VERSION,
        request.purpose,
        request.format,
        request.style,
        &request.prior_sequence,
        &request.units,
        request.max_output_bytes,
        request.max_tokens,
    ))?;

    let mut training_documents = request
        .units
        .iter()
        .map(|unit| unit.text.clone())
        .collect::<Vec<_>>();
    let lexicon_roles = [
        MeaningRole::Opening,
        MeaningRole::Claim,
        MeaningRole::Evidence,
        MeaningRole::Rule,
        MeaningRole::Detail,
        MeaningRole::Example,
        MeaningRole::SubjectA,
        MeaningRole::SubjectB,
        MeaningRole::Commonality,
        MeaningRole::Difference,
        MeaningRole::Body,
        MeaningRole::Conclusion,
        MeaningRole::Limitation,
    ];
    for style in [
        MeaningCompositionStyle::Neutral,
        MeaningCompositionStyle::Concise,
    ] {
        for role in lexicon_roles {
            training_documents.extend(
                meaning_connectors(role, style, "")
                    .iter()
                    .map(|value| (*value).to_owned()),
            );
        }
    }
    if request.format == MeaningCompositionFormat::Bullets {
        training_documents.extend(["・".to_owned(), "\n".to_owned()]);
    }
    let model = SequenceModel::train_until(&training_documents, 3, 1, deadline)?;
    let model_transition_count = model
        .counts
        .values()
        .try_fold(0usize, |total, row| total.checked_add(row.len()))
        .ok_or_else(|| {
            failure(
                "MODEL_RESOURCE_LIMIT",
                "transition count overflow in the composition model",
            )
        })?;
    let training_corpus_revision = identity(&training_documents)?;

    let mut emitted = BTreeSet::new();
    let mut steps = Vec::with_capacity(request.units.len());
    let mut output = String::new();
    let mut selected_ids = Vec::with_capacity(request.units.len());
    let mut evidence_ids = Vec::new();
    let mut seen_evidence = BTreeSet::new();
    while emitted.len() < request.units.len() {
        poll_model(deadline)?;
        let prior_index = steps.len();
        let remaining = request
            .units
            .iter()
            .enumerate()
            .filter(|(_, unit)| !emitted.contains(&unit.id))
            .collect::<Vec<_>>();
        let min_rank = remaining
            .iter()
            .map(|(_, unit)| role_rank(request.purpose, unit.role))
            .min()
            .ok_or_else(|| failure("MEANING_ORDER_CONFLICT", "no remaining semantic unit"))?;
        let eligible = remaining
            .into_iter()
            .filter(|(_, unit)| {
                role_rank(request.purpose, unit.role) == min_rank
                    && unit
                        .dependencies
                        .iter()
                        .all(|dependency| emitted.contains(dependency))
            })
            .collect::<Vec<_>>();
        if eligible.is_empty() {
            return Err(failure(
                "MEANING_ORDER_CONFLICT",
                "role ordering and declared dependencies have no admissible next unit",
            ));
        }
        let candidates_for_step = if let Some(prior_id) = request.prior_sequence.get(prior_index) {
            let candidate = eligible
                .iter()
                .copied()
                .filter(|(_, unit)| &unit.id == prior_id)
                .collect::<Vec<_>>();
            if candidate.is_empty() {
                return Err(failure(
                    "MEANING_PRIOR_SEQUENCE",
                    "prior sequence cannot be emitted under current role/dependency constraints",
                ));
            }
            candidate
        } else if prior_index < request.prior_sequence.len() {
            unreachable!("prior sequence index is bounded by emitted step count")
        } else {
            eligible
        };

        let previous_role = steps.last().map(|step: &MeaningCompositionStep| step.role);
        let mut candidates = Vec::new();
        let mut candidate_segments = Vec::new();
        for (unit_index, unit) in &candidates_for_step {
            let connectors =
                if request.format == MeaningCompositionFormat::Bullets || steps.is_empty() {
                    vec![String::new()]
                } else {
                    meaning_connectors(unit.role, request.style, "")
                        .iter()
                        .map(|connector| (*connector).to_owned())
                        .collect()
                };
            for connector in connectors {
                let segment = match request.format {
                    MeaningCompositionFormat::Paragraph => {
                        format!("{connector}{}", unit.text)
                    }
                    MeaningCompositionFormat::Bullets if steps.is_empty() => {
                        format!("・{}", unit.text)
                    }
                    MeaningCompositionFormat::Bullets => format!("\n・{}", unit.text),
                };
                candidates.push(MeaningCandidate {
                    unit_index: *unit_index,
                    connector,
                    segment: segment.clone(),
                });
                candidate_segments.push(segment);
            }
        }
        let probabilities =
            restricted_segment_probabilities(&model, &output, &candidate_segments, deadline)?;
        let best_index = (0..candidates.len())
            .max_by(|left, right| {
                probabilities[*left]
                    .cmp(&probabilities[*right])
                    .then_with(|| candidates[*right].segment.cmp(&candidates[*left].segment))
                    .then_with(|| {
                        request.units[candidates[*right].unit_index]
                            .id
                            .cmp(&request.units[candidates[*left].unit_index].id)
                    })
            })
            .ok_or_else(|| failure("EMPTY_TOKEN_SUPPORT", "no candidate unit can be selected"))?;
        let candidate = &candidates[best_index];
        let unit = &request.units[candidate.unit_index];
        let mut admissible_continuations = candidates
            .iter()
            .map(|candidate| MeaningContinuationOption {
                unit_id: request.units[candidate.unit_index].id.clone(),
                connector: candidate.connector.clone(),
            })
            .collect::<Vec<_>>();
        admissible_continuations.sort_by(|left, right| {
            (&left.unit_id, &left.connector).cmp(&(&right.unit_id, &right.connector))
        });
        let step_context_sha256 = identity(&(
            MEANING_CONTEXT_VERSION,
            context_state_sha256.as_str(),
            request.purpose,
            request.format,
            request.style,
            previous_role,
            &selected_ids,
            &output,
            &candidate_segments,
            &role_sequence,
        ))?;
        output.push_str(&candidate.segment);
        selected_ids.push(unit.id.clone());
        emitted.insert(unit.id.clone());
        for evidence_id in &unit.evidence_ids {
            if seen_evidence.insert(evidence_id.clone()) {
                evidence_ids.push(evidence_id.clone());
            }
        }
        steps.push(MeaningCompositionStep {
            unit_id: unit.id.clone(),
            role: unit.role,
            evidence_ids: unit.evidence_ids.clone(),
            connector: candidate.connector.clone(),
            admissible_continuations,
            selected_probability: rational_text(&probabilities[best_index]),
            context_state_sha256: step_context_sha256,
        });
    }

    let projection = model.project_bytes(output.as_bytes())?;
    if projection.recover_bytes()? != output.as_bytes() {
        return Err(failure(
            "TOKEN_PROJECTION_INTEGRITY",
            "generated meaning sequence did not survive its lossless token projection",
        ));
    }
    if output.len() > request.max_output_bytes || projection.tokens.len() > request.max_tokens {
        return Err(failure(
            "MEANING_BUDGET",
            "composed sequence exceeds the declared byte or token budget",
        ));
    }
    let expected_ids = request
        .units
        .iter()
        .map(|unit| unit.id.clone())
        .collect::<BTreeSet<_>>();
    if selected_ids.iter().cloned().collect::<BTreeSet<_>>() != expected_ids
        || selected_ids.len() != request.units.len()
    {
        return Err(failure(
            "MEANING_OBJECTIVE_UNSATISFIED",
            "the decoder failed exact once-only coverage of all supplied semantic units",
        ));
    }
    Ok(MeaningCompositionReport {
        purpose: request.purpose,
        format: request.format,
        style: request.style,
        text: output,
        steps,
        required_unit_ids: selected_ids,
        evidence_ids,
        context_state_sha256,
        token_space_version: "typed-japanese-character-space-v1".into(),
        conditional_distribution_version: MEANING_DISTRIBUTION_VERSION.into(),
        model_revision: model.revision()?,
        model_training_lineage: "ephemeral per-request fit over supplied semantic-unit text and the versioned role-by-style connective lexicon, retaining lexicon multiplicity; no cross-request learning".into(),
        training_corpus_revision,
        transform_version: model.version.clone(),
        transform_order: model.order,
        transform_smoothing: model.smoothing,
        model_document_count: model.document_count,
        model_vocabulary_size: model.vocabulary.len(),
        model_context_count: model.counts.len(),
        model_transition_count,
        sequence_token_count: projection.tokens.len(),
        literal_fallback_version: LOSSLESS_TOKEN_ADAPTER.into(),
        composition_grammar_version: MEANING_GRAMMAR_VERSION.into(),
        objective: "greedy maximum exact probability over the next finite admissible segment at each role-eligible step; require one terminal sentence per unit; preserve every typed unit exactly once; satisfy dependency and semantic-role order; add connectors only at sentence boundaries or bullets; obey output byte/token budgets".into(),
        decoder_version: MEANING_DECODER_VERSION.into(),
        tie_policy: "highest exact probability, then lexicographically smallest emitted segment, then smallest unit ID".into(),
        guarantee: Guarantee::Unknown,
        factual_status: "TYPED_INPUT_UNVERIFIED".into(),
    })
}

// Relation reports can have many proof units or long source values.
// Use the model ceiling for their grammar without shrinking stored values.
pub(crate) const MAX_RELATION_GENERATION_BYTES: usize = MAX_MODEL_BYTES;
pub(crate) const MAX_EXACT_FIELD_GENERATION_BYTES: usize = MAX_MODEL_BYTES;
// The lossless math projection can use one token per byte, plus EOS.
pub(crate) const MAX_EXACT_FIELD_GENERATION_TOKENS: usize = MAX_MODEL_TOKENS + 1;

struct MeaningGenerationLimits {
    units: usize,
    unit_bytes: usize,
    bytes: usize,
    tokens: usize,
    fragments: usize,
}

impl MeaningGenerationLimits {
    fn for_request(request: &MeaningGenerationRequest) -> Self {
        if matches!(
            request.purpose,
            MeaningCompositionPurpose::Compare | MeaningCompositionPurpose::Explain
        ) {
            Self {
                units: 128,
                unit_bytes: MAX_RELATION_GENERATION_BYTES,
                bytes: MAX_RELATION_GENERATION_BYTES,
                tokens: MAX_MODEL_TOKENS,
                fragments: 4096,
            }
        } else if request.units.iter().any(|unit| {
            unit.fragments
                .iter()
                .any(|fragment| matches!(fragment, MeaningGrammarFragment::ExactField { .. }))
        }) {
            Self {
                units: MAX_MEANING_UNITS,
                unit_bytes: MAX_EXACT_FIELD_GENERATION_BYTES,
                bytes: MAX_EXACT_FIELD_GENERATION_BYTES,
                tokens: MAX_EXACT_FIELD_GENERATION_TOKENS,
                fragments: 512,
            }
        } else {
            Self {
                units: MAX_MEANING_UNITS,
                unit_bytes: MAX_MEANING_UNIT_BYTES,
                bytes: MAX_MEANING_OUTPUT_BYTES,
                tokens: MAX_MEANING_TOKENS,
                fragments: 512,
            }
        }
    }
}

fn validate_meaning_generation_request(
    request: &MeaningGenerationRequest,
    limits: &MeaningGenerationLimits,
) -> Result<()> {
    if request.units.is_empty() || request.units.len() > limits.units {
        return Err(failure(
            "MEANING_UNIT_LIMIT",
            format!(
                "meaning generation requires 1..={} Core-authored grammar units",
                limits.units
            ),
        ));
    }
    if request.max_output_bytes == 0
        || request.max_output_bytes > limits.bytes
        || request.max_tokens == 0
        || request.max_tokens > limits.tokens
    {
        return Err(failure(
            "MEANING_BUDGET",
            "output byte or token budget is outside the grammar purpose envelope",
        ));
    }

    let mut by_id = BTreeMap::new();
    let mut role_counts = BTreeMap::<MeaningRole, usize>::new();
    let mut grammar_bytes = 0usize;
    let mut fragment_count = 0usize;
    for (index, unit) in request.units.iter().enumerate() {
        if !valid_meaning_id(&unit.id, 64) || by_id.insert(unit.id.clone(), index).is_some() {
            return Err(failure(
                "MEANING_UNIT_ID",
                "grammar unit IDs must be unique bounded ASCII identifiers",
            ));
        }
        let rank = role_rank(request.purpose, unit.role);
        if rank == usize::MAX {
            return Err(failure(
                "MEANING_ROLE_PURPOSE_MISMATCH",
                "a grammar unit role is not admitted for its purpose",
            ));
        }
        *role_counts.entry(unit.role).or_default() += 1;
        if unit.semantic_sha256.len() != 64
            || !unit
                .semantic_sha256
                .bytes()
                .all(|byte| byte.is_ascii_hexdigit())
        {
            return Err(failure(
                "MEANING_SEMANTIC_IDENTITY",
                "every grammar unit must carry a Core semantic SHA-256",
            ));
        }
        if unit.fragments.is_empty() || unit.fragments.len() > 64 {
            return Err(failure(
                "MEANING_GRAMMAR_LIMIT",
                "each grammar unit requires one to sixty-four fragments",
            ));
        }
        let mut possible_unit_bytes = 0usize;
        for fragment in &unit.fragments {
            fragment_count += 1;
            let fragment_bytes = match fragment {
                MeaningGrammarFragment::Literal { value } => {
                    validate_grammar_text(value, false, limits.unit_bytes)?;
                    possible_unit_bytes = possible_unit_bytes
                        .checked_add(value.len())
                        .ok_or_else(|| failure("MEANING_GRAMMAR_LIMIT", "unit size overflow"))?;
                    value.len()
                }
                MeaningGrammarFragment::ExactField { value } => {
                    if value.is_empty()
                        || value.len() > limits.unit_bytes
                        || value == EOS
                        || value
                            .chars()
                            .any(|ch| ch.is_control() && !ch.is_whitespace())
                    {
                        return Err(failure(
                            "MEANING_GRAMMAR_TEXT",
                            "exact semantic field exceeds its text envelope",
                        ));
                    }
                    possible_unit_bytes = possible_unit_bytes
                        .checked_add(value.len())
                        .ok_or_else(|| failure("MEANING_GRAMMAR_LIMIT", "unit size overflow"))?;
                    value.len()
                }
                MeaningGrammarFragment::Choice { slot, alternatives } => {
                    if !valid_meaning_id(slot, 64)
                        || alternatives.is_empty()
                        || alternatives.len() > 16
                    {
                        return Err(failure(
                            "MEANING_GRAMMAR_LIMIT",
                            "choice slots require an identifier and one to sixteen alternatives",
                        ));
                    }
                    let mut unique = BTreeSet::new();
                    let mut max_length = 0usize;
                    for alternative in alternatives {
                        validate_grammar_text(alternative, true, limits.unit_bytes)?;
                        if !unique.insert(alternative) {
                            return Err(failure(
                                "MEANING_GRAMMAR_CHOICE",
                                "choice alternatives must be unique",
                            ));
                        }
                        max_length = max_length.max(alternative.len());
                    }
                    for left in alternatives {
                        for right in alternatives {
                            if left != right && left.starts_with(right) {
                                return Err(failure(
                                    "MEANING_GRAMMAR_CHOICE",
                                    "choice alternatives cannot be prefixes of one another",
                                ));
                            }
                        }
                    }
                    possible_unit_bytes = possible_unit_bytes
                        .checked_add(max_length)
                        .ok_or_else(|| failure("MEANING_GRAMMAR_LIMIT", "unit size overflow"))?;
                    alternatives.iter().try_fold(0usize, |total, value| {
                        total.checked_add(value.len()).ok_or_else(|| {
                            failure("MEANING_GRAMMAR_LIMIT", "grammar byte count overflow")
                        })
                    })?
                }
            };
            grammar_bytes = grammar_bytes
                .checked_add(fragment_bytes)
                .ok_or_else(|| failure("MEANING_GRAMMAR_LIMIT", "grammar byte count overflow"))?;
        }
        if possible_unit_bytes > limits.unit_bytes {
            return Err(failure(
                "MEANING_UNIT_TEXT",
                "the longest realization of a grammar unit exceeds its byte envelope",
            ));
        }
        if unit.evidence_ids.len() > 16
            || unit
                .evidence_ids
                .iter()
                .any(|id| !valid_meaning_id(id, 128))
            || unit.evidence_ids.iter().collect::<BTreeSet<_>>().len() != unit.evidence_ids.len()
        {
            return Err(failure(
                "MEANING_EVIDENCE_ID",
                "grammar evidence labels must be unique bounded ASCII identifiers",
            ));
        }
        if unit.dependencies.len() > limits.units
            || unit
                .dependencies
                .iter()
                .any(|dependency| !valid_meaning_id(dependency, 64) || dependency == &unit.id)
            || unit.dependencies.iter().collect::<BTreeSet<_>>().len() != unit.dependencies.len()
        {
            return Err(failure(
                "MEANING_DEPENDENCY",
                "grammar dependencies must be distinct bounded unit IDs and cannot reference self",
            ));
        }
    }
    if grammar_bytes > limits.bytes || fragment_count > limits.fragments {
        return Err(failure(
            "MEANING_GRAMMAR_LIMIT",
            "semantic grammar exceeds its byte or fragment envelope",
        ));
    }
    for unit in &request.units {
        for dependency in &unit.dependencies {
            let Some(&dependency_index) = by_id.get(dependency) else {
                return Err(failure(
                    "MEANING_DEPENDENCY",
                    format!(
                        "grammar unit {} references unknown dependency {dependency}",
                        unit.id
                    ),
                ));
            };
            if role_rank(request.purpose, request.units[dependency_index].role)
                > role_rank(request.purpose, unit.role)
            {
                return Err(failure(
                    "MEANING_ORDER_CONFLICT",
                    "a grammar unit cannot depend on a later semantic-role stage",
                ));
            }
        }
    }

    use MeaningCompositionPurpose::{Compare, Explain, ShortComposition};
    use MeaningRole::{Body, Claim, Commonality, Difference, Evidence, Rule, SubjectA, SubjectB};
    let covers_purpose = match request.purpose {
        Explain => {
            role_counts.get(&Claim).copied().unwrap_or(0) > 0
                && (role_counts.get(&Evidence).copied().unwrap_or(0) > 0
                    || role_counts.get(&Rule).copied().unwrap_or(0) > 0)
        }
        Compare => {
            role_counts.get(&SubjectA).copied().unwrap_or(0) > 0
                && role_counts.get(&SubjectB).copied().unwrap_or(0) > 0
                && (role_counts.get(&Commonality).copied().unwrap_or(0) > 0
                    || role_counts.get(&Difference).copied().unwrap_or(0) > 0)
        }
        ShortComposition => role_counts.get(&Body).copied().unwrap_or(0) > 0,
    };
    if !covers_purpose {
        return Err(failure(
            "MEANING_ROLE_COVERAGE",
            "Core grammar units do not cover their declared semantic purpose",
        ));
    }
    Ok(())
}

fn meaning_generation_order(request: &MeaningGenerationRequest) -> Result<Vec<usize>> {
    let mut emitted = BTreeSet::new();
    let mut order = Vec::with_capacity(request.units.len());
    while order.len() < request.units.len() {
        let min_rank = request
            .units
            .iter()
            .enumerate()
            .filter(|(_, unit)| !emitted.contains(&unit.id))
            .map(|(_, unit)| role_rank(request.purpose, unit.role))
            .min()
            .ok_or_else(|| failure("MEANING_ORDER_CONFLICT", "no grammar unit remains"))?;
        let mut eligible = request
            .units
            .iter()
            .enumerate()
            .filter(|(_, unit)| {
                !emitted.contains(&unit.id)
                    && role_rank(request.purpose, unit.role) == min_rank
                    && unit
                        .dependencies
                        .iter()
                        .all(|dependency| emitted.contains(dependency))
            })
            .collect::<Vec<_>>();
        if eligible.is_empty() {
            return Err(failure(
                "MEANING_ORDER_CONFLICT",
                "role ordering and declared dependencies have no admissible next grammar unit",
            ));
        }
        eligible.sort_by(|(_, left), (_, right)| left.id.cmp(&right.id));
        let (index, unit) = eligible[0];
        emitted.insert(unit.id.clone());
        order.push(index);
    }
    Ok(order)
}

fn validate_grammar_text(value: &str, trim: bool, max_bytes: usize) -> Result<()> {
    if value.is_empty()
        || value.len() > max_bytes
        || (trim && value.trim() != value)
        || value.chars().any(char::is_control)
    {
        return Err(failure(
            "MEANING_GRAMMAR_TEXT",
            "grammar text must be non-empty, bounded, and free of control characters",
        ));
    }
    Ok(())
}

fn semantic_context_tail(model: &SequenceModel, history: &[String]) -> Result<Vec<String>> {
    let width = model.order.saturating_sub(1);
    let tail = &history[history.len().saturating_sub(width)..];
    let mut padded = vec![BOS.to_owned(); width.saturating_sub(tail.len())];
    padded.extend_from_slice(tail);
    for length in (0..=width).rev() {
        let context = padded[padded.len().saturating_sub(length)..].to_vec();
        if model.counts.contains_key(&serde_json::to_string(&context)?) {
            return Ok(context);
        }
    }
    Ok(Vec::new())
}

struct MeaningGenerationDecoder<'a> {
    model: &'a SequenceModel,
    history: Vec<String>,
    output: String,
    token_steps: Vec<MeaningGenerationTokenStep>,
    deadline: Instant,
}

impl<'a> MeaningGenerationDecoder<'a> {
    fn new(model: &'a SequenceModel, deadline: Instant) -> Self {
        Self {
            model,
            history: Vec::new(),
            output: String::new(),
            token_steps: Vec::new(),
            deadline,
        }
    }

    fn step(
        &mut self,
        unit_id: &str,
        fragment_index: usize,
        admissible: &BTreeSet<String>,
        selected_override: Option<&str>,
    ) -> Result<String> {
        if admissible.is_empty()
            || admissible
                .iter()
                .any(|token| token.chars().count() != 1 && token != EOS)
        {
            return Err(failure(
                "EMPTY_TOKEN_SUPPORT",
                "grammar decoder requires a nonempty set of single-character tokens",
            ));
        }
        let distribution =
            meaning_next_token_distribution(self.model, &self.history, admissible, self.deadline)?;
        let selected = if let Some(selected) = selected_override {
            if !distribution.contains_key(selected) {
                return Err(failure(
                    "MEANING_GRAMMAR_TRANSITION",
                    "sequence-objective choice is outside the current grammar support",
                ));
            }
            selected.to_owned()
        } else {
            distribution
                .iter()
                .max_by(
                    |(left_token, left_probability), (right_token, right_probability)| {
                        left_probability
                            .cmp(right_probability)
                            .then_with(|| right_token.cmp(left_token))
                    },
                )
                .map(|(token, _)| token.clone())
                .ok_or_else(|| {
                    failure("EMPTY_TOKEN_SUPPORT", "grammar token distribution is empty")
                })?
        };
        let selected_probability = distribution.get(&selected).ok_or_else(|| {
            failure(
                "EMPTY_TOKEN_SUPPORT",
                "selected grammar token has no conditional probability",
            )
        })?;
        let selected_probability = rational_text(selected_probability);
        self.record_step(
            unit_id,
            fragment_index,
            &selected,
            admissible.iter().cloned().collect(),
            distribution
                .iter()
                .map(|(token, probability)| MeaningGenerationDistributionEntry {
                    token: token.clone(),
                    probability: rational_text(probability),
                })
                .collect(),
            selected_probability,
        )?;
        Ok(selected)
    }

    fn record_step(
        &mut self,
        unit_id: &str,
        fragment_index: usize,
        selected: &str,
        admissible_tokens: Vec<String>,
        distribution: Vec<MeaningGenerationDistributionEntry>,
        selected_probability: String,
    ) -> Result<()> {
        let context = semantic_context_tail(self.model, &self.history)?;
        let context_state_sha256 = identity(&(
            MEANING_GENERATION_SCHEMA,
            unit_id,
            fragment_index,
            self.output.len(),
            &context,
        ))?;
        self.token_steps.push(MeaningGenerationTokenStep {
            unit_id: unit_id.into(),
            fragment_index,
            token: selected.into(),
            admissible_tokens,
            distribution,
            selected_probability,
            context_state_sha256,
        });
        if selected == EOS {
            self.history.push(EOS.into());
        } else {
            self.output.push_str(selected);
            self.history.extend(self.model.encode(selected));
            if self.history.len() > self.model.order.saturating_sub(1) {
                let remove = self.history.len() - self.model.order.saturating_sub(1);
                self.history.drain(..remove);
            }
        }
        Ok(())
    }

    fn emit_exact_field(
        &mut self,
        unit_id: &str,
        fragment_index: usize,
        value: &str,
    ) -> Result<()> {
        poll_model(self.deadline)?;
        // The typed value is the only admissible token. A large rational
        // need not duplicate a proof and probability for every digit.
        self.record_step(
            unit_id,
            fragment_index,
            value,
            vec![value.into()],
            vec![MeaningGenerationDistributionEntry {
                token: value.into(),
                probability: "1".into(),
            }],
            "1".into(),
        )
    }

    fn emit_literal(&mut self, unit_id: &str, fragment_index: usize, value: &str) -> Result<()> {
        for token in value.chars().map(|ch| ch.to_string()) {
            poll_model(self.deadline)?;
            let selected = self.step(
                unit_id,
                fragment_index,
                &BTreeSet::from([token.clone()]),
                None,
            )?;
            if selected != token {
                return Err(failure(
                    "MEANING_GRAMMAR_TRANSITION",
                    "the token decoder did not preserve a required semantic literal",
                ));
            }
        }
        Ok(())
    }

    fn emit_choice(
        &mut self,
        unit_id: &str,
        fragment_index: usize,
        alternatives: &[String],
    ) -> Result<()> {
        let tokenized = alternatives
            .iter()
            .map(|alternative| {
                alternative
                    .chars()
                    .map(|ch| ch.to_string())
                    .collect::<Vec<_>>()
            })
            .collect::<Vec<_>>();
        let probabilities =
            meaning_choice_probabilities(self.model, &self.history, alternatives, self.deadline)?;
        let best_index = (0..alternatives.len())
            .max_by(|left, right| {
                probabilities[*left]
                    .cmp(&probabilities[*right])
                    .then_with(|| alternatives[*right].cmp(&alternatives[*left]))
            })
            .ok_or_else(|| failure("EMPTY_TOKEN_SUPPORT", "no complete grammar choice remains"))?;
        let selected_tokens = &tokenized[best_index];
        let mut active = (0..tokenized.len()).collect::<Vec<_>>();
        let mut position = 0usize;
        loop {
            poll_model(self.deadline)?;
            let admissible = active
                .iter()
                .filter_map(|index| tokenized[*index].get(position).cloned())
                .collect::<BTreeSet<_>>();
            if admissible.is_empty() {
                return Err(failure(
                    "MEANING_GRAMMAR_CHOICE",
                    "finite grammar choices did not provide a next token",
                ));
            }
            let selected_token = selected_tokens.get(position).ok_or_else(|| {
                failure(
                    "MEANING_GRAMMAR_CHOICE",
                    "the selected grammar sequence ended before its trie path",
                )
            })?;
            let selected = self.step(unit_id, fragment_index, &admissible, Some(selected_token))?;
            active.retain(|index| tokenized[*index].get(position) == Some(&selected));
            position += 1;
            if active.is_empty() {
                return Err(failure(
                    "MEANING_GRAMMAR_CHOICE",
                    "the decoder selected outside the finite grammar choice set",
                ));
            }
            if tokenized[best_index].len() == position {
                if active.len() != 1 || active[0] != best_index {
                    return Err(failure(
                        "MEANING_GRAMMAR_CHOICE",
                        "prefix-overlapping alternatives cannot be terminated deterministically",
                    ));
                }
                return Ok(());
            }
        }
    }
}

fn meaning_generation_training_documents(
    request: &MeaningGenerationRequest,
) -> Result<Vec<String>> {
    let mut documents = Vec::new();
    for unit in &request.units {
        for fragment in &unit.fragments {
            match fragment {
                MeaningGrammarFragment::Literal { value } => documents.push(value.clone()),
                // Exact fields constrain the grammar. The fitted lexical
                // distribution only sees wording and connectors.
                MeaningGrammarFragment::ExactField { .. } => {}
                MeaningGrammarFragment::Choice { alternatives, .. } => {
                    documents.extend(alternatives.iter().cloned());
                }
            }
        }
    }
    for role in [
        MeaningRole::Opening,
        MeaningRole::Claim,
        MeaningRole::Evidence,
        MeaningRole::Rule,
        MeaningRole::Detail,
        MeaningRole::Example,
        MeaningRole::SubjectA,
        MeaningRole::SubjectB,
        MeaningRole::Commonality,
        MeaningRole::Difference,
        MeaningRole::Body,
        MeaningRole::Conclusion,
        MeaningRole::Limitation,
    ] {
        documents.extend(
            meaning_connectors(role, request.style, &request.locale)
                .iter()
                .map(|value| (*value).to_owned()),
        );
    }
    if request.format == MeaningCompositionFormat::Bullets {
        documents.extend(["・".to_owned(), "\n".to_owned()]);
    }
    if request.purpose == MeaningCompositionPurpose::Compare {
        // Repeated comparison axes share the same lexical fragments. The
        // request still contains every occurrence required by the decoder.
        let mut seen = BTreeSet::new();
        documents.retain(|document| seen.insert(document.clone()));
    }
    let total = documents.iter().try_fold(0usize, |total, document| {
        total
            .checked_add(document.len())
            .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "grammar corpus size overflow"))
    })?;
    model_bytes(total)?;
    Ok(documents)
}

/// Generate a bounded sequence by walking Core's finite semantic grammar one
/// character token at a time. The model sees grammar atoms and semantic slots,
/// not a list of completed response surfaces.
pub fn generate_semantic_meaning(
    request: &MeaningGenerationRequest,
) -> Result<MeaningGenerationOutput> {
    generate_semantic_meaning_until(request, model_deadline())
}

pub fn generate_semantic_meaning_until(
    request: &MeaningGenerationRequest,
    deadline: Instant,
) -> Result<MeaningGenerationOutput> {
    generate_semantic_meaning_with_rules_until(request, &[], deadline)
}

pub(crate) fn replay_semantic_meaning_with_rules(
    request: &MeaningGenerationRequest,
    rule_documents: &[String],
) -> Result<MeaningGenerationOutput> {
    generate_semantic_meaning_with_rules_until(request, rule_documents, model_deadline())
}

pub(crate) fn generate_semantic_meaning_with_rules_until(
    request: &MeaningGenerationRequest,
    rule_documents: &[String],
    deadline: Instant,
) -> Result<MeaningGenerationOutput> {
    poll_model(deadline)?;
    let limits = MeaningGenerationLimits::for_request(request);
    validate_meaning_generation_request(request, &limits)?;
    let training_documents = meaning_generation_training_documents(request)?;
    let (model, training_corpus_revision, training_lineage) = if rule_documents.is_empty() {
        (
            SequenceModel::train_until(&training_documents, 3, 1, deadline)?,
            identity(&training_documents)?,
            "ephemeral non-neural char n-gram fit over individual typed grammar fragments and lexical alternatives; no complete response surfaces and no cross-request learning",
        )
    } else {
        let mut model = SequenceModel::train_until(rule_documents, 3, 1, deadline)?;
        model.learn_until(&training_documents, deadline)?;
        (
            model,
            identity(&(
                "retained-rule-grammar-v1",
                rule_documents,
                &training_documents,
            ))?,
            "non-neural char n-gram learned from retained shared rule grammar fragments, then from current typed grammar fragments and lexical alternatives",
        )
    };
    let context_state_sha256 = identity(&(
        MEANING_GENERATION_SCHEMA,
        request,
        &training_corpus_revision,
        model.revision()?,
    ))?;

    let mut decoder = MeaningGenerationDecoder::new(&model, deadline);
    let mut unit_traces = Vec::with_capacity(request.units.len());
    let mut evidence_ids = Vec::new();
    let mut seen_evidence = BTreeSet::new();
    let generation_order = meaning_generation_order(request)?;
    for (unit_index, source_index) in generation_order.iter().copied().enumerate() {
        let unit = &request.units[source_index];
        poll_model(deadline)?;
        let byte_start = decoder.output.len();
        if unit_index > 0 {
            if request.format == MeaningCompositionFormat::Paragraph {
                decoder.emit_choice(
                    &unit.id,
                    usize::MAX,
                    &meaning_connectors(unit.role, request.style, &request.locale)
                        .iter()
                        .map(|value| (*value).to_owned())
                        .collect::<Vec<_>>(),
                )?;
            } else {
                decoder.emit_literal(&unit.id, usize::MAX, "\n・")?;
            }
        } else if request.format == MeaningCompositionFormat::Bullets {
            decoder.emit_literal(&unit.id, usize::MAX, "・")?;
        }
        for (fragment_index, fragment) in unit.fragments.iter().enumerate() {
            match fragment {
                MeaningGrammarFragment::Literal { value } => {
                    decoder.emit_literal(&unit.id, fragment_index, value)?
                }
                MeaningGrammarFragment::ExactField { value } => {
                    decoder.emit_exact_field(&unit.id, fragment_index, value)?
                }
                MeaningGrammarFragment::Choice { alternatives, .. } => {
                    decoder.emit_choice(&unit.id, fragment_index, alternatives)?
                }
            }
        }
        let byte_end = decoder.output.len();
        let text = decoder
            .output
            .get(byte_start..byte_end)
            .ok_or_else(|| failure("MEANING_REVERSE_CHECK", "generated unit span is invalid"))?
            .to_owned();
        if text.is_empty() || text.len() > limits.unit_bytes {
            return Err(failure(
                "MEANING_UNIT_TEXT",
                "generated unit is empty or exceeds its semantic byte envelope",
            ));
        }
        let surface_sha256 = identity(&(
            unit.id.as_str(),
            unit.role,
            &unit.evidence_ids,
            &unit.dependencies,
            unit.semantic_sha256.as_str(),
            text.as_str(),
        ))?;
        unit_traces.push(MeaningGenerationUnitTrace {
            unit_id: unit.id.clone(),
            role: unit.role,
            evidence_ids: unit.evidence_ids.clone(),
            dependencies: unit.dependencies.clone(),
            semantic_sha256: unit.semantic_sha256.clone(),
            surface_sha256,
            text,
            byte_start,
            byte_end,
        });
        for evidence_id in &unit.evidence_ids {
            if seen_evidence.insert(evidence_id.clone()) {
                evidence_ids.push(evidence_id.clone());
            }
        }
    }

    let ends_in_exact_field = generation_order.last().is_some_and(|index| {
        matches!(
            request.units[*index].fragments.last(),
            Some(MeaningGrammarFragment::ExactField { .. })
        )
    });
    if !ends_in_exact_field
        && !decoder
            .output
            .chars()
            .last()
            .is_some_and(|ch| matches!(ch, '。' | '！' | '？' | '.' | '!' | '?'))
    {
        return Err(failure(
            "MEANING_GRAMMAR_TERMINATION",
            "the complete generated sequence must end at a declared sentence or exact-value boundary",
        ));
    }
    let admissible_eos = BTreeSet::from([EOS.to_owned()]);
    let last_unit_id = unit_traces
        .last()
        .map(|unit| unit.unit_id.as_str())
        .unwrap_or_default();
    decoder.step(last_unit_id, usize::MAX, &admissible_eos, None)?;
    let text_length = decoder
        .token_steps
        .len()
        .checked_sub(1)
        .ok_or_else(|| failure("MEANING_DECODER_BUDGET", "EOS step is missing"))?;
    if decoder.output.len() > request.max_output_bytes
        || decoder.token_steps.len() > request.max_tokens
    {
        return Err(failure(
            "MEANING_DECODER_BUDGET",
            "generated sequence exceeds its explicit byte or token budget",
        ));
    }
    let projection = model.project_bytes_until(decoder.output.as_bytes(), deadline)?;
    if projection.recover_bytes()? != decoder.output.as_bytes() {
        return Err(failure(
            "TOKEN_PROJECTION_INTEGRITY",
            "generated meaning did not survive its lossless token round trip",
        ));
    }
    let sequence_token_count = projection.tokens.len();
    if sequence_token_count + 1 > request.max_tokens {
        return Err(failure(
            "MEANING_DECODER_BUDGET",
            "lossless output tokens plus EOS exceed the declared token budget",
        ));
    }
    let required_unit_ids = unit_traces
        .iter()
        .map(|unit| unit.unit_id.clone())
        .collect::<Vec<_>>();
    let round_trip_sha256 = identity(&(
        MEANING_GENERATION_SCHEMA,
        &request.units,
        &unit_traces,
        decoder.output.as_str(),
        &projection.raw_sha256,
        sequence_token_count,
        text_length,
    ))?;
    let mut model_transition_count = 0usize;
    for row in model.counts.values() {
        model_transition_count = model_transition_count
            .checked_add(row.len())
            .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "transition count overflow"))?;
    }
    let model_revision = identity(&(model.revision()?, LOSSLESS_TOKEN_ADAPTER))?;
    let report = MeaningGenerationReport {
        schema: MEANING_GENERATION_SCHEMA.into(),
        text: decoder.output.clone(),
        units: unit_traces,
        required_unit_ids,
        evidence_ids,
        token_steps: decoder.token_steps.clone(),
        context_state_sha256,
        token_space_version: if request.units.iter().any(|unit| {
            unit.fragments.iter().any(|fragment| matches!(fragment, MeaningGrammarFragment::ExactField { .. }))
        }) {
            "core-japanese-char-exact-field-grammar-space-v1"
        } else {
            "core-japanese-char-grammar-space-v1"
        }.into(),
        conditional_distribution_version: MEANING_DISTRIBUTION_VERSION.into(),
        model_revision: model_revision.clone(),
        model_artifact_ref: None,
        model_training_lineage: training_lineage.into(),
        training_corpus_revision,
        transform_version: model.version.clone(),
        transform_order: model.order,
        transform_smoothing: model.smoothing,
        model_document_count: model.document_count,
        model_vocabulary_size: model.vocabulary.len(),
        model_context_count: model.counts.len(),
        model_transition_count,
        sequence_token_count,
        decoder_token_count: decoder.token_steps.len(),
        lossless_projection: projection.clone(),
        grammar_version: MEANING_GENERATION_GRAMMAR_VERSION.into(),
        objective: "for each local grammar choice select the complete alternative with maximum exact rational conditional sequence probability; score and record every token under the finite active grammar support; preserve every required semantic unit and proof reference once; terminate with explicit EOS under the byte/token budget".into(),
        decoder_version: MEANING_GENERATION_DECODER_VERSION.into(),
        seed: None,
        tie_policy: "no random seed; highest exact rational conditional sequence probability per grammar choice, then lexicographically smallest alternative".into(),
        stop_reason: "EOS".into(),
        semantic_round_trip_sha256: round_trip_sha256,
        max_output_bytes: request.max_output_bytes,
        max_tokens: request.max_tokens,
    };
    let emission = ModelEmission {
        text: decoder.output,
        model_revision,
        sequence_probability: None,
        authorized_surfaces: None,
        token_count: sequence_token_count,
        objective: report.objective.clone(),
        decoder_version: report.decoder_version.clone(),
        context_hashes: decoder
            .token_steps
            .iter()
            .take(text_length)
            .map(|step| step.context_state_sha256.clone())
            .collect(),
        lossless_projection: projection,
    };
    Ok(MeaningGenerationOutput {
        model,
        emission,
        report,
    })
}

impl SequenceModel {
    /// A versioned successor projection. The inherited NFKC/UNK methods remain
    /// unchanged and their existing comparison vectors still apply only there.
    pub fn project_bytes(&self, bytes: &[u8]) -> Result<LosslessTokenProjection> {
        self.project_bytes_until(bytes, model_deadline())
    }
    fn project_bytes_until(
        &self,
        bytes: &[u8],
        deadline: Instant,
    ) -> Result<LosslessTokenProjection> {
        poll_model(deadline)?;
        model_bytes(bytes.len())?;
        let mut tokens = Vec::new();
        let mut at = 0;
        while at < bytes.len() {
            poll_model(deadline)?;
            let (valid_length, invalid_length) = match std::str::from_utf8(&bytes[at..]) {
                Ok(value) => (value.len(), 0),
                Err(error) => (
                    error.valid_up_to(),
                    error
                        .error_len()
                        .unwrap_or(bytes.len() - at - error.valid_up_to()),
                ),
            };
            let valid = std::str::from_utf8(&bytes[at..at + valid_length]).map_err(|_| {
                failure(
                    "TOKEN_PROJECTION_INTEGRITY",
                    "invalid validated UTF-8 prefix",
                )
            })?;
            for ch in valid.chars() {
                poll_model(deadline)?;
                let symbol = ch.to_string();
                if self.vocabulary.contains(&symbol) {
                    tokens.push(LosslessToken::KnownChar { symbol });
                } else {
                    let mut buffer = [0u8; 4];
                    for value in ch.encode_utf8(&mut buffer).as_bytes() {
                        tokens.push(LosslessToken::LiteralByte { value: *value });
                    }
                }
            }
            at += valid_length;
            for value in &bytes[at..at + invalid_length] {
                tokens.push(LosslessToken::LiteralByte { value: *value });
            }
            at += invalid_length;
        }
        poll_model(deadline)?;
        Ok(LosslessTokenProjection {
            version: LOSSLESS_TOKEN_ADAPTER.into(),
            raw_sha256: minidora_domain::digest(bytes),
            tokens,
        })
    }
    fn literal_distribution(
        &self,
        history: &[String],
    ) -> Result<Vec<(LosslessToken, BigRational)>> {
        let inherited = self.distribution(history)?;
        let unknown = inherited
            .get(UNK)
            .ok_or_else(|| failure("INVALID_MODEL", "missing unknown-token probability"))?;
        let byte_probability = unknown / BigRational::from_integer(BigInt::from(256));
        let mut distribution = Vec::new();
        for (symbol, probability) in inherited {
            if symbol == UNK {
                continue;
            }
            let token = if symbol == EOS {
                LosslessToken::End
            } else {
                LosslessToken::KnownChar { symbol }
            };
            distribution.push((token, probability));
        }
        for value in 0..=255 {
            distribution.push((
                LosslessToken::LiteralByte { value },
                byte_probability.clone(),
            ));
        }
        Ok(distribution)
    }
    /// The exact inherited UNK mass is divided among the 256 literal-byte
    /// tokens. Known-character probabilities stay equal; unknown byte histories
    /// condition as UNK steps. This is an explicit successor implementation
    /// choice, not asserted equivalence to old character-level unknown scoring.
    pub fn next_lossless_distribution(
        &self,
        raw_prefix: &[u8],
    ) -> Result<Vec<(LosslessToken, BigRational)>> {
        self.validate()?;
        let projection = self.project_bytes(raw_prefix)?;
        let history = projection
            .tokens
            .iter()
            .map(|token| match token {
                LosslessToken::KnownChar { symbol } => symbol.clone(),
                _ => UNK.into(),
            })
            .collect::<Vec<_>>();
        self.literal_distribution(&history)
    }
    pub fn lossless_sequence_probability(&self, bytes: &[u8]) -> Result<BigRational> {
        self.lossless_sequence_probability_until(bytes, model_deadline())
    }
    pub fn lossless_sequence_probability_until(
        &self,
        bytes: &[u8],
        deadline: Instant,
    ) -> Result<BigRational> {
        self.validate_until(deadline)?;
        model_bytes(bytes.len())?;
        let projection = self.project_bytes_until(bytes, deadline)?;
        let mut probability = BigRational::one();
        let mut history = Vec::new();
        for token in projection
            .tokens
            .into_iter()
            .chain(std::iter::once(LosslessToken::End))
        {
            poll_model(deadline)?;
            let next = match &token {
                LosslessToken::KnownChar { symbol } => {
                    self.conditional_probability(&history, symbol, deadline)?
                }
                LosslessToken::LiteralByte { .. } => {
                    self.conditional_probability(&history, UNK, deadline)?
                        / BigRational::from_integer(BigInt::from(256))
                }
                LosslessToken::End => self.conditional_probability(&history, EOS, deadline)?,
            };
            probability = probability_product(probability, next, deadline)?;
            history.push(match token {
                LosslessToken::KnownChar { symbol } => symbol,
                _ => UNK.into(),
            });
            if history.len() > self.order - 1 {
                history.remove(0);
            }
        }
        Ok(probability)
    }
    pub fn train(documents: &[String], order: usize, smoothing: u64) -> Result<Self> {
        Self::train_until(documents, order, smoothing, model_deadline())
    }
    pub fn train_until(
        documents: &[String],
        order: usize,
        smoothing: u64,
        deadline: Instant,
    ) -> Result<Self> {
        poll_model(deadline)?;
        if !(1..=16).contains(&order) || smoothing == 0 {
            return Err(failure(
                "MODEL_CONFIGURATION",
                "order must be 1..16 and smoothing positive",
            ));
        }
        let mut model = Self {
            order,
            smoothing,
            ..Self::default()
        };
        model.learn_until(documents, deadline)?;
        Ok(model)
    }
    pub fn learn(&mut self, documents: &[String]) -> Result<()> {
        self.learn_until(documents, model_deadline())
    }
    pub fn learn_until(&mut self, documents: &[String], deadline: Instant) -> Result<()> {
        self.validate_until(deadline)?;
        let mut total = 0usize;
        for text in documents {
            poll_model(deadline)?;
            total = total
                .checked_add(text.len())
                .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "training byte count overflow"))?;
            model_bytes(total)?;
        }
        let mut candidate = self.clone();
        candidate.learn_in_place(documents, deadline)?;
        poll_model(deadline)?;
        *self = candidate;
        Ok(())
    }
    fn learn_in_place(&mut self, documents: &[String], deadline: Instant) -> Result<()> {
        for text in documents {
            poll_model(deadline)?;
            model_bytes(text.len())?;
            let normalized: String = text
                .nfkc()
                .collect::<String>()
                .replace("\r\n", "\n")
                .replace('\r', "\n");
            poll_model(deadline)?;
            model_bytes(normalized.len())?;
            let tokens: Vec<String> = normalized.chars().map(|ch| ch.to_string()).collect();
            self.vocabulary.extend(tokens.iter().cloned());
            let mut history = vec![BOS.to_string(); self.order - 1];
            for token in tokens.into_iter().chain(std::iter::once(EOS.into())) {
                poll_model(deadline)?;
                for width in 0..self.order {
                    let context = &history[history.len().saturating_sub(width)..];
                    let key = serde_json::to_string(context)?;
                    let count = self
                        .counts
                        .entry(key)
                        .or_default()
                        .entry(token.clone())
                        .or_default();
                    *count = count.checked_add(1).ok_or_else(|| {
                        failure("MODEL_RESOURCE_LIMIT", "transition count overflow")
                    })?;
                }
                if self.counts.len() > MAX_MODEL_CONTEXTS
                    || self.vocabulary.len() > MAX_MODEL_VOCABULARY
                {
                    return Err(failure(
                        "MODEL_RESOURCE_LIMIT",
                        "training context/vocabulary admission limit exceeded",
                    ));
                }
                history.push(token);
                if history.len() > self.order - 1 {
                    history.remove(0);
                }
            }
            self.document_count = self
                .document_count
                .checked_add(1)
                .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "document count overflow"))?;
        }
        self.validate_until(deadline)
    }
    pub fn validate(&self) -> Result<()> {
        self.validate_until(model_deadline())
    }
    fn validate_until(&self, deadline: Instant) -> Result<()> {
        poll_model(deadline)?;
        if self.counts.len() > MAX_MODEL_CONTEXTS || self.vocabulary.len() > MAX_MODEL_VOCABULARY {
            return Err(failure(
                "MODEL_RESOURCE_LIMIT",
                "model context/vocabulary admission limit exceeded",
            ));
        }
        if self.version != "inherited-char-ngram-v1"
            || !(1..=16).contains(&self.order)
            || self.smoothing == 0
            || !self.vocabulary.contains(EOS)
            || !self.vocabulary.contains(UNK)
            || self.vocabulary.contains(BOS)
            || self
                .vocabulary
                .iter()
                .any(|token| token != EOS && token != UNK && token.chars().count() != 1)
        {
            return Err(failure(
                "INVALID_MODEL",
                "invalid model configuration or vocabulary",
            ));
        }
        let mut transitions = 0usize;
        for (key, counts) in &self.counts {
            poll_model(deadline)?;
            transitions = transitions
                .checked_add(counts.len())
                .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "transition count overflow"))?;
            if transitions > MAX_MODEL_TRANSITIONS {
                return Err(failure(
                    "MODEL_RESOURCE_LIMIT",
                    "model transition admission limit exceeded",
                ));
            }
            if key.len() > 512 || counts.len() > MAX_MODEL_VOCABULARY {
                return Err(failure(
                    "MODEL_RESOURCE_LIMIT",
                    "model context/row record exceeds its admission envelope",
                ));
            }
            let context: Vec<String> = serde_json::from_str(key)?;
            if context.len() >= self.order
                || context
                    .iter()
                    .any(|v| v != BOS && !self.vocabulary.contains(v))
                || counts
                    .iter()
                    .any(|(token, count)| *count == 0 || !self.vocabulary.contains(token))
            {
                return Err(failure("INVALID_MODEL", "invalid model transition"));
            }
        }
        Ok(())
    }
    pub fn revision(&self) -> Result<String> {
        identity(self)
    }
    fn encode(&self, text: &str) -> Vec<String> {
        text.nfkc()
            .collect::<String>()
            .replace("\r\n", "\n")
            .replace('\r', "\n")
            .chars()
            .map(|ch| {
                let token = ch.to_string();
                if self.vocabulary.contains(&token) {
                    token
                } else {
                    UNK.into()
                }
            })
            .collect()
    }
    fn context(&self, history: &[String]) -> Result<Vec<String>> {
        let width = self.order - 1;
        let tail = &history[history.len().saturating_sub(width)..];
        let mut padded = vec![BOS.into(); width.saturating_sub(tail.len())];
        padded.extend_from_slice(tail);
        for length in (0..=width).rev() {
            let context = padded[padded.len().saturating_sub(length)..].to_vec();
            if self.counts.contains_key(&serde_json::to_string(&context)?) {
                return Ok(context);
            }
        }
        Ok(Vec::new())
    }
    fn conditional_probability(
        &self,
        history: &[String],
        token: &str,
        deadline: Instant,
    ) -> Result<BigRational> {
        poll_model(deadline)?;
        if !self.vocabulary.contains(token) {
            return Err(failure(
                "EMPTY_TOKEN_SUPPORT",
                "requested token is outside the finite vocabulary",
            ));
        }
        let context = self.context(history)?;
        let counts = self.counts.get(&serde_json::to_string(&context)?);
        let mut total = BigInt::zero();
        if let Some(rows) = counts {
            for value in rows.values() {
                poll_model(deadline)?;
                total += BigInt::from(*value);
            }
        }
        let denominator =
            total + BigInt::from(self.smoothing) * BigInt::from(self.vocabulary.len());
        let count = counts
            .and_then(|rows| rows.get(token))
            .copied()
            .unwrap_or(0);
        Ok(BigRational::new(
            BigInt::from(count) + BigInt::from(self.smoothing),
            denominator,
        ))
    }
    fn distribution(&self, history: &[String]) -> Result<BTreeMap<String, BigRational>> {
        self.distribution_until(history, model_deadline())
    }
    fn distribution_until(
        &self,
        history: &[String],
        deadline: Instant,
    ) -> Result<BTreeMap<String, BigRational>> {
        poll_model(deadline)?;
        let context = self.context(history)?;
        let counts = self.counts.get(&serde_json::to_string(&context)?);
        let mut total = BigInt::zero();
        if let Some(rows) = counts {
            for value in rows.values() {
                poll_model(deadline)?;
                total += BigInt::from(*value);
            }
        }
        let denominator =
            total + BigInt::from(self.smoothing) * BigInt::from(self.vocabulary.len());
        let mut distribution = BTreeMap::new();
        for token in &self.vocabulary {
            poll_model(deadline)?;
            let count = counts
                .and_then(|rows| rows.get(token))
                .copied()
                .unwrap_or(0);
            distribution.insert(
                token.clone(),
                BigRational::new(
                    BigInt::from(count) + BigInt::from(self.smoothing),
                    denominator.clone(),
                ),
            );
        }
        Ok(distribution)
    }
    pub fn next_distribution(&self, prefix: &str) -> Result<BTreeMap<String, BigRational>> {
        let deadline = model_deadline();
        self.validate_until(deadline)?;
        model_bytes(prefix.len())?;
        self.distribution_until(&self.encode(prefix), deadline)
    }
    pub fn sequence_probability(&self, text: &str) -> Result<BigRational> {
        self.sequence_probability_until(text, model_deadline())
    }
    pub fn sequence_probability_until(&self, text: &str, deadline: Instant) -> Result<BigRational> {
        self.validate_until(deadline)?;
        model_bytes(text.len())?;
        let mut probability = BigRational::one();
        let mut history = Vec::new();
        let tokens = self.encode(text);
        if tokens.len() > MAX_MODEL_TOKENS {
            return Err(failure(
                "MODEL_RESOURCE_LIMIT",
                "normalized sequence token admission limit exceeded",
            ));
        }
        for token in tokens.into_iter().chain(std::iter::once(EOS.into())) {
            poll_model(deadline)?;
            let next = self.conditional_probability(&history, &token, deadline)?;
            probability = probability_product(probability, next, deadline)?;
            history.push(token);
            if history.len() > self.order - 1 {
                history.remove(0);
            }
        }
        Ok(probability)
    }
    /// Deterministic greedy decoding. Exhaustion is an error, not synthetic EOS.
    pub fn decode(&self, prefix: &str, max_tokens: usize) -> Result<String> {
        let deadline = model_deadline();
        self.validate_until(deadline)?;
        model_bytes(prefix.len())?;
        if max_tokens == 0 || max_tokens > MAX_MODEL_TOKENS {
            return Err(failure(
                "MODEL_RESOURCE_LIMIT",
                "invalid decoder token budget",
            ));
        }
        let mut history = self.encode(prefix);
        let mut text = String::new();
        for _ in 0..max_tokens {
            poll_model(deadline)?;
            let distribution = self.distribution_until(&history, deadline)?;
            let mut best: Option<(&String, &BigRational)> = None;
            for (token, probability) in &distribution {
                if best.is_none_or(|(_, current)| probability > current) {
                    best = Some((token, probability));
                }
            }
            let token = best
                .ok_or_else(|| failure("EMPTY_TOKEN_SUPPORT", "no admissible next token"))?
                .0;
            if token == EOS {
                return Ok(text);
            }
            if token == UNK {
                return Err(failure("UNKNOWN_TOKEN", "decoder selected unknown symbol"));
            }
            text.push_str(token);
            history.push(token.clone());
            if history.len() > self.order - 1 {
                history.remove(0);
            }
        }
        Err(failure(
            "DECODER_BUDGET",
            "decoder did not reach EOS within the explicit token budget",
        ))
    }
    /// Select only among Core-authorized semantically equivalent full surfaces.
    /// This bounded sequence objective is deliberately distinct from unrestricted
    /// conversation generation; callers must verify all alternatives beforehand.
    pub fn realize_supported(
        &self,
        alternatives: &[String],
        max_tokens: usize,
    ) -> Result<ModelEmission> {
        self.realize_supported_until(alternatives, max_tokens, model_deadline())
    }
    pub fn realize_supported_until(
        &self,
        alternatives: &[String],
        max_tokens: usize,
        deadline: Instant,
    ) -> Result<ModelEmission> {
        poll_model(deadline)?;
        self.validate_until(deadline)?;
        let max_tokens = max_tokens.min(MAX_MODEL_TOKENS);
        if max_tokens == 0 || alternatives.len() > 64 {
            return Err(failure(
                "MODEL_RESOURCE_LIMIT",
                "decoder token/candidate admission limit exceeded",
            ));
        }
        let mut total = 0usize;
        for text in alternatives {
            total = total
                .checked_add(text.len())
                .ok_or_else(|| failure("MODEL_RESOURCE_LIMIT", "candidate byte count overflow"))?;
            model_bytes(total)?;
        }
        if alternatives.is_empty() {
            return Err(failure(
                "EMPTY_TOKEN_SUPPORT",
                "no Core-authorized surface sequence",
            ));
        }
        // A singleton has no selection to make. Preserve its exact projection
        // and token budget without multiplying an irrelevant full-sequence score.
        let (text, probability) = if alternatives.len() == 1 {
            poll_model(deadline)?;
            let text = &alternatives[0];
            if self
                .project_bytes_until(text.as_bytes(), deadline)?
                .tokens
                .len()
                > max_tokens
            {
                return Err(failure(
                    "DECODER_BUDGET",
                    "no authorized surface satisfies the token budget",
                ));
            }
            (text, None)
        } else {
            let mut best: Option<(&String, BigRational)> = None;
            for text in alternatives {
                poll_model(deadline)?;
                if self
                    .project_bytes_until(text.as_bytes(), deadline)?
                    .tokens
                    .len()
                    > max_tokens
                {
                    continue;
                }
                let probability =
                    self.lossless_sequence_probability_until(text.as_bytes(), deadline)?;
                if best.as_ref().is_none_or(|(old, score)| {
                    probability > *score || (probability == *score && text < *old)
                }) {
                    best = Some((text, probability));
                }
            }
            let (text, probability) = best.ok_or_else(|| {
                failure(
                    "DECODER_BUDGET",
                    "no authorized surface satisfies the token budget",
                )
            })?;
            (text, Some(probability))
        };
        let mut history = Vec::new();
        let mut context_hashes = Vec::new();
        let lossless_projection = self.project_bytes_until(text.as_bytes(), deadline)?;
        if lossless_projection.recover_bytes()? != text.as_bytes() {
            return Err(failure(
                "TOKEN_PROJECTION_INTEGRITY",
                "emission bytes changed during tokenization",
            ));
        }
        for literal in &lossless_projection.tokens {
            poll_model(deadline)?;
            let token = match literal {
                LosslessToken::KnownChar { symbol } => symbol.clone(),
                _ => UNK.into(),
            };
            context_hashes.push(identity(&self.context(&history)?)?);
            history.push(token);
            if history.len() > self.order - 1 {
                history.remove(0);
            }
        }
        poll_model(deadline)?;
        let model_revision = identity(&(self.revision()?, LOSSLESS_TOKEN_ADAPTER))?;
        poll_model(deadline)?;
        let ranked_candidates = probability.is_some();
        Ok(ModelEmission {
            text: text.clone(),
            model_revision,
            sequence_probability: probability.map(|value| rational_text(&value)),
            authorized_surfaces: (alternatives.len() > 1).then(|| alternatives.to_vec()),
            token_count: lossless_projection.tokens.len(),
            objective: if ranked_candidates {
                "maximum exact sequence probability over Core-authorized equivalent surfaces".into()
            } else {
                "single candidate preserved losslessly; candidate ranking was not applicable".into()
            },
            decoder_version: if ranked_candidates {
                "bounded-finite-surface-literal-exact-v1".into()
            } else {
                "bounded-finite-surface-literal-singleton-v1".into()
            },
            context_hashes,
            lossless_projection,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn calculation_sequence_quantity_references_are_complete_operands() {
        let code = |error| match error {
            minidora_domain::Error::Contract { code, .. } => code,
            other => panic!("unexpected error: {other}"),
        };
        let mut prior = BTreeMap::from([(
            "u".into(),
            SequenceValue {
                exact_value: "3 m".into(),
                artifact_sha256: minidora_domain::digest(b"component fixture, not a Core artifact"),
            },
        )]);
        for source in [
            "2@{u}+1 m",
            "@{u}m+1 mm",
            "@{u}/s+1 m/s",
            "1/@{u}+1/3 m",
            "@{u}*2",
            "(@{u})+1 m",
            "@{u}^2+1 m",
            "1e+@{u}+1 m",
            "1E-@{u}+1 m",
            "１ｅ＋@{u}＋１ m",
            "1e−@{u}+1 m",
            "1 e-@{u}+1 e-3m",
            "@{u}",
        ] {
            assert_eq!(
                code(calculate_sequence_expression(source, &prior).unwrap_err()),
                "CALCULATION_REFERENCE_CONTEXT",
                "{source}"
            );
        }
        for (source, evaluated, exact) in [
            ("@{u}+1 m", "3 m+1 m", "4 m"),
            ("-@{u}+1 m", "-3 m+1 m", "-2 m"),
            ("−@{u}+1 m", "−3 m+1 m", "-2 m"),
            ("＋@{u}+1 m", "＋3 m+1 m", "4 m"),
            ("@{u}＋@{u}", "3 m＋3 m", "6 m"),
        ] {
            let actual = calculate_sequence_expression(source, &prior).unwrap();
            assert_eq!(actual.evaluated_expression, evaluated);
            assert_eq!(actual.calculation.exact_value, exact);
            for (i, reference) in actual.consumed.iter().enumerate() {
                assert_eq!(reference.occurrence, i);
                assert_eq!(
                    &source[reference.expression_start..reference.expression_end],
                    "@{u}"
                );
                assert_eq!(reference.exact_value, "3 m");
                assert_eq!(reference.artifact_sha256, prior["u"].artifact_sha256);
            }
        }
        for unit in ["e", "m/1e"] {
            prior.get_mut("u").unwrap().exact_value = format!("3 {unit}");
            let actual =
                calculate_sequence_expression(&format!("1 {unit}+@{{u}}"), &prior).unwrap();
            assert_eq!(actual.calculation.exact_value, format!("4 {unit}"));
        }
        prior.get_mut("u").unwrap().exact_value = "3".into();
        assert_eq!(
            code(calculate_sequence_expression("2@{u}+1", &prior).unwrap_err()),
            "INVALID_EXPRESSION"
        );
        let actual = calculate_sequence_expression("10/@{u}+@{u}", &prior).unwrap();
        assert_eq!(actual.evaluated_expression, "10/(3)+(3)");
        assert_eq!(actual.calculation.exact_value, "19/3");
        assert_eq!(actual.consumed.len(), 2);
    }
    #[test]
    fn basic_document_numeric_tokens_cannot_be_reclassified_as_unit_suffixes() {
        for text in [
            "1e3",
            "1e-3",
            "1e3/2",
            "1e3-2e3",
            "1/2e3",
            "1e1025/m",
            "1/2e1025/m",
        ] {
            assert_eq!(decimal_quantity_parts(text), None, "{text}");
        }
        for (text, number, unit) in [
            ("1e3m", "1e3", "m"),
            ("1e3 e3", "1e3", "e3"),
            ("1 eV", "1", "eV"),
            ("1 e1025/m", "1", "e1025/m"),
        ] {
            assert_eq!(decimal_quantity_parts(text), Some((number, unit)));
        }
        for (text, expected) in [
            ("1e3+2e3", "3000"),
            ("1e3-2e3", "-1000"),
            ("1/2e3+1/4e3", "3/4000"),
            ("1e3/2+1e3/4", "750"),
            ("1e3m+2e3m", "3000 m"),
            ("1e3 e3+2e3 e3", "3000 e3"),
            ("1 eV+2 eV", "3 eV"),
            ("1/2m+1/4m", "3/4 m"),
            ("1/2 e3+1/4 e3", "3/4 e3"),
        ] {
            assert_eq!(calculate(text).unwrap().exact_value, expected, "{text}");
        }
        for text in [
            "1e1025+2e1025",
            "1e1025/m+2e1025/m",
            "1/2e1025/m+1/4e1025/m",
        ] {
            assert!(
                matches!(calculate(text), Err(minidora_domain::Error::Contract {code,..}) if code=="EXPONENT_LIMIT"),
                "{text}"
            );
        }
        let prior = calculate("1e3+2e3").unwrap();
        assert_eq!(
            correct_binary_operand(&prior, 1, "3e3")
                .unwrap()
                .exact_value,
            "4000"
        );
    }
    #[test]
    fn exact_arithmetic_and_precedence() {
        for (input, expected) in [
            ("0.1+0.2", "3/10"),
            ("1/3+1/6", "1/2"),
            ("２＋３×４", "14"),
            ("-2^2", "-4"),
            ("2^3^2", "512"),
            ("2^-3", "1/8"),
            ("1.25e2/5", "25"),
        ] {
            assert_eq!(calculate(input).unwrap().exact_value, expected, "{input}");
        }
    }
    #[test]
    fn exact_addition_and_subtraction_preserve_or_convert_units() {
        let mixed = calculate("1 km + 500 m").unwrap();
        assert_eq!(mixed.expression, "1 km + 500 m");
        assert_eq!(mixed.exact_value, "1500 m");
        assert_eq!(
            mixed.steps,
            ["1 km = 1000 m", "500 m = 500 m", "1000 m + 500 m = 1500 m"]
        );

        let decimal = calculate("0.1 km - 25 m").unwrap();
        assert_eq!(decimal.exact_value, "75 m");
        assert_eq!(
            decimal.steps,
            ["1/10 km = 100 m", "25 m = 25 m", "100 m - 25 m = 75 m"]
        );

        let same_unit = calculate("1.25 kg + 0.5 kg").unwrap();
        assert_eq!(same_unit.exact_value, "7/4 kg");
        assert_eq!(same_unit.steps, ["5/4 kg + 1/2 kg = 7/4 kg"]);
    }

    #[test]
    fn incompatible_mixed_units_are_a_typed_stop() {
        let error = calculate("1 km + 2 s").unwrap_err();
        assert!(
            matches!(error, minidora_domain::Error::Contract { code, .. } if code == "UNIT_MISMATCH")
        );
    }

    #[test]
    fn operand_correction_builds_a_new_exact_binary_calculation() {
        let prior = calculate("1 km + 500 m").unwrap();
        let corrected = correct_binary_operand(&prior, 1, "600 m").unwrap();
        assert_eq!(corrected.expression, "1 km + 600 m");
        assert_eq!(corrected.exact_value, "1600 m");
        assert_eq!(prior.exact_value, "1500 m");

        let omitted_unit = correct_binary_operand(&prior, 1, "700").unwrap();
        assert_eq!(omitted_unit.expression, "1 km + 700 m");
        assert_eq!(omitted_unit.exact_value, "1700 m");

        let unitless = calculate("2+3").unwrap();
        let changed = correct_binary_operand(&unitless, 0, "4").unwrap();
        assert_eq!(changed.expression, "4 + 3");
        assert_eq!(changed.exact_value, "7");

        assert!(correct_binary_operand(&unitless, 1, "5 km").is_err());
        assert_eq!(
            correct_binary_operand(&calculate("2 * 3").unwrap(), 1, "4")
                .unwrap()
                .exact_value,
            "8"
        );
        assert_eq!(
            correct_binary_operand(&calculate("12 / 3").unwrap(), 1, "4")
                .unwrap()
                .exact_value,
            "3"
        );
        assert_eq!(
            correct_binary_operand(&calculate("10 % 3").unwrap(), 1, "4")
                .unwrap()
                .exact_value,
            "2"
        );
        assert_eq!(
            correct_binary_operand(&calculate("2 ** 3").unwrap(), 1, "4")
                .unwrap()
                .exact_value,
            "16"
        );
        assert_eq!(
            correct_binary_operand(&calculate("2 ^ 3").unwrap(), 1, "4")
                .unwrap()
                .exact_value,
            "16"
        );
        let unit_product = correct_binary_operand(&calculate("2 * 3").unwrap(), 1, "4 m");
        assert!(matches!(
            unit_product,
            Err(minidora_domain::Error::Contract { code, .. })
                if code == "UNIT_OPERATION_UNSUPPORTED"
        ));
        assert!(correct_binary_operand(&calculate("2+3*4").unwrap(), 1, "4").is_err());
        let inconsistent = Calculation {
            expression: "2+3".into(),
            exact_value: "999".into(),
            steps: Vec::new(),
        };
        assert!(correct_binary_operand(&inconsistent, 1, "4").is_err());
    }

    #[test]
    fn parser_rejects_partial_or_unbounded_execution() {
        for input in [
            "2+3;rm", "1/0", "2^99999", "sqrt(4)", "0^0", "1+", "1e99999",
        ] {
            assert!(calculate(input).is_err(), "{input}");
        }
        assert!(calculate(&format!("{}1{}", "(".repeat(80), ")".repeat(80))).is_err());
    }
    #[test]
    fn inherited_ngram_exact_vector() {
        let mut documents = vec!["猫。".to_string(); 10];
        documents.push("犬。".into());
        let model = SequenceModel::train(&documents, 2, 1).unwrap();
        let distribution = model.next_distribution("").unwrap();
        assert_eq!(
            distribution.values().cloned().sum::<BigRational>(),
            BigRational::one()
        );
        assert_eq!(rational_text(&distribution["猫"]), "11/16");
        assert_eq!(
            rational_text(&model.sequence_probability("猫。").unwrap()),
            "121/320"
        );
        assert_eq!(
            rational_text(&model.sequence_probability("犬。").unwrap()),
            "1/32"
        );
        let restored: SequenceModel =
            serde_json::from_slice(&serde_json::to_vec(&model).unwrap()).unwrap();
        assert_eq!(restored.revision().unwrap(), model.revision().unwrap());
        assert_eq!(
            restored
                .next_distribution("未知")
                .unwrap()
                .values()
                .cloned()
                .sum::<BigRational>(),
            BigRational::one()
        );
    }
    #[test]
    fn finite_supported_decoding_preserves_admitted_content() {
        let model = SequenceModel::train(&["計算結果は5です。".into()], 3, 1).unwrap();
        let emission = model
            .realize_supported(&["計算結果は5です。".into()], 100)
            .unwrap();
        assert_eq!(emission.text, "計算結果は5です。");
        assert!(!emission.context_hashes.is_empty());
        assert_eq!(emission.sequence_probability, None);
        assert_eq!(
            emission.decoder_version,
            "bounded-finite-surface-literal-singleton-v1"
        );
        assert!(
            emission
                .objective
                .contains("candidate ranking was not applicable")
        );
        let serialized = serde_json::to_value(&emission).unwrap();
        assert!(serialized.get("sequence_probability").is_none());
        let restored: ModelEmission = serde_json::from_value(serialized).unwrap();
        assert_eq!(restored.sequence_probability, None);
        let alternatives = vec!["計算結果は5です。".into(), "計算結果は6です。".into()];
        let ranked = model.realize_supported(&alternatives, 100).unwrap();
        assert!(ranked.sequence_probability.is_some());
        assert_eq!(ranked.authorized_surfaces, Some(alternatives));
        let serialized = serde_json::to_value(&ranked).unwrap();
        let restored: ModelEmission = serde_json::from_value(serialized).unwrap();
        assert_eq!(restored.sequence_probability, ranked.sequence_probability);
        assert_eq!(restored.authorized_surfaces, ranked.authorized_surfaces);
        assert_eq!(
            ranked.decoder_version,
            "bounded-finite-surface-literal-exact-v1"
        );
        assert!(model.realize_supported(&[], 100).is_err());
        assert!(model.realize_supported(&["長い文字列".into()], 1).is_err());
    }

    #[test]
    fn calculation_explanation_surfaces_retain_expression_steps_and_exact_value() {
        let calculation = calculate("2+3*4").unwrap();
        let surfaces = calculation_explanation_surfaces(&calculation);
        assert_eq!(surfaces.len(), 2);
        assert_ne!(surfaces[0], surfaces[1]);
        for surface in &surfaces {
            assert!(surface.contains(&calculation.expression));
            assert!(surface.contains(&calculation.exact_value));
            for step in &calculation.steps {
                assert!(surface.contains(step));
            }
        }

        let literal = calculate("7").unwrap();
        assert!(literal.steps.is_empty());
        for surface in calculation_explanation_surfaces(&literal) {
            assert!(surface.contains("演算過程はありません。"));
            assert!(surface.contains(&literal.exact_value));
        }
    }

    #[test]
    fn relation_explanation_surfaces_preserve_core_units_and_vary_only_transition() {
        let units = vec![
            "提示された証拠が支える結論: ココは動物である。".into(),
            "直接提示された前提: ココは鳥である（根拠ID: fact:bird）".into(),
            "適用規則: 鳥なら動物（規則ID: rule:bird-animal）".into(),
            "この説明は保存された前提・規則に基づきます。".into(),
        ];
        let surfaces = relation_explanation_surfaces(&units);
        assert_eq!(surfaces.len(), 2);
        assert_ne!(surfaces[0], surfaces[1]);
        for surface in &surfaces {
            for unit in &units {
                assert!(surface.contains(unit));
            }
        }
    }

    #[test]
    fn relation_profile_surfaces_preserve_all_claim_and_provenance_units() {
        let units = vec![
            "「ココ」の紹介文案です。".into(),
            "会話で提示された前提では、ココは鳥である（前提ID: fact:bird）。".into(),
            "保存された規則から、ココは動物であると導かれます（導出ID: fact:animal）。".into(),
            "この案は保存記録の範囲に限り、現実世界の真偽は確認していません。".into(),
        ];
        let surfaces = relation_profile_surfaces(&units);
        assert_eq!(surfaces.len(), 2);
        assert_ne!(surfaces[0], surfaces[1]);
        for surface in &surfaces {
            for unit in &units {
                assert!(surface.contains(unit));
            }
        }
    }

    #[test]
    fn meaning_distribution_backs_off_to_observed_admissible_support_and_normalizes() {
        let documents = [
            "X!red".to_owned(),
            "X!red".to_owned(),
            "X!blue".to_owned(),
            "Y!stop".to_owned(),
        ];
        let model = SequenceModel::train(&documents, 3, 1).unwrap();
        let probabilities = restricted_segment_probabilities(
            &model,
            "Y!",
            &["red".into(), "blue".into()],
            model_deadline(),
        )
        .unwrap();
        assert_eq!(
            probabilities,
            vec![
                BigRational::new(BigInt::from(3), BigInt::from(5)),
                BigRational::new(BigInt::from(2), BigInt::from(5)),
            ]
        );
        assert_eq!(
            probabilities.iter().cloned().sum::<BigRational>(),
            BigRational::one()
        );
    }
}

#[cfg(test)]
mod lossless_tests {
    use super::*;
    #[test]
    fn successor_projection_preserves_unknown_unicode_and_invalid_utf8() {
        let model = SequenceModel::train(&["A猫。".into()], 2, 1).unwrap();
        for bytes in ["Ａ🙂猫\r\n".as_bytes(), &[0xff, 0, 0xfe, 0xe3, 0x81][..]] {
            let projection = model.project_bytes(bytes).unwrap();
            assert_eq!(projection.recover_bytes().unwrap(), bytes);
            assert!(
                projection
                    .tokens
                    .iter()
                    .any(|token| matches!(token, LosslessToken::LiteralByte { .. }))
            );
        }
        let mut projection = model.project_bytes("🙂".as_bytes()).unwrap();
        projection.raw_sha256 = "modified".into();
        assert!(projection.recover_bytes().is_err());
    }
    #[test]
    fn successor_distribution_is_exact_and_comparison_boundary_is_explicit() {
        let model = SequenceModel::train(&["A猫。".into()], 2, 1).unwrap();
        let distribution = model.next_lossless_distribution(&[]).unwrap();
        assert_eq!(
            distribution
                .iter()
                .map(|(_, probability)| probability.clone())
                .sum::<BigRational>(),
            BigRational::one()
        );
        let inherited = model.next_distribution("").unwrap();
        let literal_a = distribution
            .iter()
            .find(
                |(token, _)| matches!(token, LosslessToken::KnownChar { symbol } if symbol == "A"),
            )
            .unwrap();
        assert_eq!(literal_a.1, inherited["A"]);
        assert_eq!(
            model.sequence_probability("A猫。").unwrap(),
            model
                .lossless_sequence_probability("A猫。".as_bytes())
                .unwrap()
        );
        assert_ne!(
            model.sequence_probability("Ａ").unwrap(),
            model
                .lossless_sequence_probability("Ａ".as_bytes())
                .unwrap()
        );
        let emission = model.realize_supported(&["Ａ🙂".into()], 20).unwrap();
        assert_eq!(
            emission.lossless_projection.recover_bytes().unwrap(),
            "Ａ🙂".as_bytes()
        );
        assert_eq!(
            emission.decoder_version,
            "bounded-finite-surface-literal-singleton-v1"
        );
    }
}

#[cfg(test)]
mod model_resource_tests {
    use super::*;
    fn code(error: minidora_domain::Error) -> String {
        match error {
            minidora_domain::Error::Contract { code, .. } => code,
            other => panic!("unexpected error {other}"),
        }
    }
    #[test]
    fn deadline_is_checked_inside_training_and_scoring() {
        let documents = vec!["abcdefghijklmno".repeat(900)];
        let started = Instant::now();
        let error =
            SequenceModel::train_until(&documents, 3, 1, started + Duration::from_micros(1))
                .unwrap_err();
        assert_eq!(code(error), "MODEL_DEADLINE");
        assert!(started.elapsed() < Duration::from_secs(2));
        let model = SequenceModel::default();
        let started = Instant::now();
        let error = model
            .realize_supported_until(
                &documents,
                MAX_MODEL_TOKENS,
                started + Duration::from_micros(1),
            )
            .unwrap_err();
        assert_eq!(code(error), "MODEL_DEADLINE");
        assert!(started.elapsed() < Duration::from_secs(2));
    }
    #[test]
    fn long_exact_products_stop_before_unbounded_big_integer_growth() {
        let model = SequenceModel::default();
        let text = "untrained-symbols".repeat(700);
        let started = Instant::now();
        let error = model
            .lossless_sequence_probability_until(text.as_bytes(), started + Duration::from_secs(2))
            .unwrap_err();
        assert_eq!(code(error), "MODEL_RESOURCE_LIMIT");
        assert!(started.elapsed() < Duration::from_secs(2));
        assert_eq!(
            code(model.sequence_probability(&text).unwrap_err()),
            "MODEL_RESOURCE_LIMIT"
        );
        let emission = model
            .realize_supported(std::slice::from_ref(&text), MAX_MODEL_TOKENS)
            .unwrap();
        assert_eq!(emission.text, text);
        assert_eq!(emission.sequence_probability, None);
        assert_eq!(
            emission.decoder_version,
            "bounded-finite-surface-literal-singleton-v1"
        );
        assert_eq!(
            emission.lossless_projection.recover_bytes().unwrap(),
            text.as_bytes()
        );
    }
    #[test]
    fn shared_byte_admission_and_failed_learning_preserve_model_state() {
        let mut model = SequenceModel::default();
        let original = model.revision().unwrap();
        let oversized = "x".repeat(MAX_MODEL_BYTES + 1);
        assert_eq!(
            code(model.project_bytes(oversized.as_bytes()).unwrap_err()),
            "MODEL_RESOURCE_LIMIT"
        );
        assert_eq!(
            code(model.sequence_probability(&oversized).unwrap_err()),
            "MODEL_RESOURCE_LIMIT"
        );
        assert_eq!(
            code(
                model
                    .lossless_sequence_probability(oversized.as_bytes())
                    .unwrap_err()
            ),
            "MODEL_RESOURCE_LIMIT"
        );
        assert_eq!(
            code(model.learn(&[oversized]).unwrap_err()),
            "MODEL_RESOURCE_LIMIT"
        );
        assert_eq!(model.revision().unwrap(), original);
    }
}
