/*
 *  Copyright (C) 2017 Clément Ronzon
 *
 *  This file is part of SolarWaterHeaterMonitor.
 *
 *  SolarWaterHeaterMonitor is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  SolarWaterHeaterMonitor is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with SolarWaterHeaterMonitor.  If not, see <http://www.gnu.org/licenses/>.
 */


/*
 * When deploying a new version remember to flash the ESP8266's code and update the 4 gauges in the Widgy Widget
 *
 * Script Properties (Project Settings > Script Properties, kept out of source control):
 *  - SPREADSHEET_ID: ID of the spreadsheet holding the 'data', 'config' and 'report' sheets.
 *  - API_TOKEN:      shared secret, must match API_TOKEN in the ESP8266's secrets.h. Letters and digits only
 *                    (it is sent unencoded in the query string). doPost rejects every request while it is unset.
 *
 * doPost responds with the polling rate (a positive integer) on success, or with "ERR <code>" on failure,
 * which the ESP8266 rejects as an invalid rate. Failures are written to Cloud Logging (console.error).
 */

const SCRIPT_PROPERTIES = PropertiesService.getScriptProperties();
const SPREADSHEET_ID = SCRIPT_PROPERTIES.getProperty('SPREADSHEET_ID');
const HEADER_ROWS = 1; // Header row(s) of the 'data' sheet, never deleted
const PRUNE_ROWS = 1000; // Oldest data rows deleted at once when the spreadsheet is full
const READINGS_COUNT = 4; // Integer values sent by the ESP8266 in valCsv
const INTEGER_PATTERN = /^-?\d+$/;
const SENSOR_FAULT = -32768; // Sent by the Arduino for a faulty reading; stored as an empty cell
const REPORT_SENSORS = ['in', 'out', 'ambT', 'ambRH']; // Columns B:E of the 'report' sheet; rows 2-4 hold min, max, current

const ERRORS = {
    UNAUTHORIZED: {code: '#swhm-gas-401-001', message: 'Missing or invalid token'},
    TOKEN_NOT_SET: {code: '#swhm-gas-500-001', message: 'API_TOKEN Script Property is not set'},
    INVALID_PARAMS: {code: '#swhm-gas-400-001', message: 'Unexpected request parameter'},
    INVALID_READINGS: {code: '#swhm-gas-400-002', message: 'valCsv must hold exactly ' + READINGS_COUNT + ' integers'},
    INVALID_SENSOR: {code: '#swhm-gas-400-003', message: 'sensor must be one of ' + REPORT_SENSORS.join(', ')},
    WRITE_FAILED: {code: '#swhm-gas-500-002', message: 'Could not append the readings to the data sheet'},
    REPORT_FAILED: {code: '#swhm-gas-500-003', message: 'Could not build the report'},
    RATE_FAILED: {code: '#swhm-gas-500-004', message: 'Could not read the polling rate'}
};

class RequestError extends Error {
    constructor(error, metadata) {
        super(error.message);
        this.code = error.code;
        this.metadata = metadata || {};
    }
}

// Without a sensor parameter, responds with the whole report as CSV (empty on failure).
// With ?sensor=<in|out|ambT|ambRH>, responds with that sensor's [min, max, current] as JSON,
// or with {"error": {"code": ..., "message": ...}} on failure (Apps Script always answers 200).
function doGet(event) {
    let sensor = event && event.parameter && event.parameter.sensor;
    try {
        let spreadSheet = SpreadsheetApp.openById(SPREADSHEET_ID);
        if (sensor === undefined) return csvOutput(getReport(spreadSheet));
        return jsonOutput(getSensorReport(spreadSheet, sensor));
    } catch (e) {
        let error = e instanceof RequestError ? e : new RequestError(ERRORS.REPORT_FAILED);
        logError(error.code, e);
        if (sensor === undefined) return csvOutput('');
        return jsonOutput({error: {code: error.code, message: error.message}});
    }
}

function doPost(event) {
    let parameters = (event && event.parameter) || {};
    try {
        authorize(parameters.token);
        let readings = parseReadings(parameters),
            spreadSheet = SpreadsheetApp.openById(SPREADSHEET_ID);
        logToSpreadsheet(spreadSheet, readings);
        return textOutput(getRate(spreadSheet));
    } catch (e) {
        let code = e instanceof RequestError ? e.code : ERRORS.WRITE_FAILED.code;
        logError(code, e);
        return textOutput('ERR ' + code);
    }
}

function textOutput(text) {
    return ContentService.createTextOutput(String(text)).setMimeType(ContentService.MimeType.TEXT);
}

function csvOutput(text) {
    return ContentService.createTextOutput(text).setMimeType(ContentService.MimeType.CSV);
}

function jsonOutput(value) {
    return ContentService.createTextOutput(JSON.stringify(value)).setMimeType(ContentService.MimeType.JSON);
}

// Writes to Cloud Logging. Never logs the expected or received token.
function logError(code, error) {
    console.error(JSON.stringify({
        code: code,
        message: error && error.message,
        metadata: error instanceof RequestError ? error.metadata : {errorType: error && error.name},
        reference_id: Utilities.getUuid(),
        timestamp: new Date().toISOString()
    }));
}

function authorize(token) {
    let expected = SCRIPT_PROPERTIES.getProperty('API_TOKEN');
    if (!expected) throw new RequestError(ERRORS.TOKEN_NOT_SET);
    if (typeof token !== 'string' || !safeEquals(token, expected)) throw new RequestError(ERRORS.UNAUTHORIZED);
}

// Compares without returning early on the first mismatching character.
function safeEquals(a, b) {
    let diff = a.length ^ b.length;
    for (let i = 0; i < Math.max(a.length, b.length); i++) {
        diff |= (a.charCodeAt(i) || 0) ^ (b.charCodeAt(i) || 0);
    }
    return diff === 0;
}

// Accepts only token and valCsv. valCsv must hold exactly READINGS_COUNT integers (a trailing comma is allowed).
// A SENSOR_FAULT value becomes an empty string, so the cell stays empty and the report's MIN/MAX skip it.
function parseReadings(parameters) {
    for (let key in parameters) {
        if (parameters.hasOwnProperty(key) && key !== 'token' && key !== 'valCsv') {
            throw new RequestError(ERRORS.INVALID_PARAMS, {field: key});
        }
    }
    let values = String(parameters.valCsv || '').split(',');
    if (values[values.length - 1] === '') values.pop();
    if (values.length !== READINGS_COUNT || !values.every((x) => INTEGER_PATTERN.test(x))) {
        throw new RequestError(ERRORS.INVALID_READINGS, {count: values.length});
    }
    return values.map(Number).map((x) => x === SENSOR_FAULT ? '' : x);
}

// Numbers (negative ones included) are stored as numbers. Strings a sheet would read as a formula are escaped.
function toCell(value) {
    if (typeof value !== 'string') return value;
    return /^[=+\-@]/.test(value) ? "'" + value : value;
}

function getReport(spreadSheet) {
    let sheet = spreadSheet.getSheetByName('report'),
        data = sheet.getRange('B2:E4').getValues();
    return data.map((x) => x.join(",")).join("\n");
}

// Returns [min, max, current] for one sensor, read from its column of report!B2:E4.
// Sheets hands back a cell holding a boolean as true/false: those are returned as 1/0.
function getSensorReport(spreadSheet, sensor) {
    let column = REPORT_SENSORS.indexOf(sensor);
    if (column < 0) throw new RequestError(ERRORS.INVALID_SENSOR, {field: 'sensor', value: String(sensor)});
    return spreadSheet.getSheetByName('report')
        .getRange(2, 2 + column, 3, 1)
        .getValues()
        .map((row) => typeof row[0] === 'boolean' ? Number(row[0]) : row[0]);
}

function getRate(spreadSheet) {
    let sheet = spreadSheet.getSheetByName('config'),
        rate = sheet.getRange('B2').getValue(); // Rate
    if (rate === '' || rate === null) throw new RequestError(ERRORS.RATE_FAILED);
    return rate;
}

function logToSpreadsheet(spreadSheet, readings) {
    let sheet = spreadSheet.getSheetByName('data'),
        row = [new Date()].concat(readings).map(toCell);

    try {
        sheet.appendRow(row);
    } catch (e) {
        // Usually the spreadsheet's cell limit: free the oldest data rows (never the header) and retry once.
        let lastRow = sheet.getLastRow(),
            count = Math.min(PRUNE_ROWS, lastRow - HEADER_ROWS - 1); // Keep at least one data row
        if (count < 1) {
            throw new RequestError(ERRORS.WRITE_FAILED, {lastRow: lastRow, error: String(e)});
        }
        console.warn('appendRow failed (' + e + '), deleting the ' + count + ' oldest data rows');
        sheet.deleteRows(HEADER_ROWS + 1, count);
        try {
            sheet.appendRow(row); // Retry
        } catch (retryError) {
            throw new RequestError(ERRORS.WRITE_FAILED, {deletedRows: count, error: String(retryError)});
        }
    }
}
