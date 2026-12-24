/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

/*
 * country_codes.h - Country name to ISO 3166-1 alpha-2 lookup + flag emoji helper
 *
 * Returns a JavaScript snippet that defines:
 *   countryISO  — object mapping full country names to 2-letter ISO codes
 *   countryFlag(name) — converts a country name to its Unicode flag emoji
 *
 * Usage in a page:  html += getCountryFlagJS();
 */

#ifndef WEB_COUNTRY_CODES_H
#define WEB_COUNTRY_CODES_H

inline String getCountryFlagJS() {
  String js = "var countryISO={";
  // A
  js += "'Afghanistan':'AF','Albania':'AL','Algeria':'DZ','Andorra':'AD','Angola':'AO',";
  js += "'Anguilla':'AI','Antigua and Barbuda':'AG','Antigua And Barbuda':'AG',";
  js += "'Argentina':'AR','Argentina Republic':'AR','Armenia':'AM','Aruba':'AW',";
  js += "'Aland Islands':'AX','Aaland Islands':'AX','American Samoa':'AS','Ascension Island':'SH',";
  js += "'Australia':'AU','Austria':'AT','Azerbaijan':'AZ',";
  // B
  js += "'Bahamas':'BS','Bahrain':'BH','Bangladesh':'BD','Barbados':'BB','Belarus':'BY',";
  js += "'Belgium':'BE','Belize':'BZ','Benin':'BJ','Bermuda':'BM','Bhutan':'BT',";
  js += "'Bolivia':'BO','Bonaire':'BQ','Caribbean Netherlands':'BQ',";
  js += "'Bosnia and Herzegovina':'BA','Bosnia And Hercegovina':'BA','Bosnia':'BA','Botswana':'BW',";
  js += "'Brazil':'BR','British Indian Ocean Territory':'IO','British Virgin Islands':'VG',";
  js += "'Brunei':'BN','Brunei Darussalam':'BN','Bulgaria':'BG','Burkina Faso':'BF','Burundi':'BI',";
  // C
  js += "'Cabo Verde':'CV','Cape Verde':'CV','Cambodia':'KH','Cameroon':'CM','Canada':'CA',";
  js += "'Cayman Islands':'KY','Central African Republic':'CF','Chad':'TD','Chile':'CL',";
  js += "'China':'CN','Christmas Island':'CX','Cocos Islands':'CC','Cocos Keeling Islands':'CC',";
  js += "'Colombia':'CO','Comoros':'KM','Congo':'CG','Cook Islands':'CK','Corsica':'FR','Costa Rica':'CR',";
  js += "'Cote d Ivoire':'CI','Croatia':'HR','Cuba':'CU','Curacao':'CW','Cyprus':'CY',";
  js += "'Czechia':'CZ','Czech Republic':'CZ',";
  // D
  js += "'Democratic Republic of the Congo':'CD','Denmark':'DK','Djibouti':'DJ',";
  js += "'Dominica':'DM','Dominican Republic':'DO',";
  // E
  js += "'Ecuador':'EC','Egypt':'EG','El Salvador':'SV','Equatorial Guinea':'GQ',";
  js += "'Eritrea':'ER','Estonia':'EE','Eswatini':'SZ','Swaziland':'SZ','Swasiland':'SZ','Ethiopia':'ET',";
  // F
  js += "'Falkland Islands':'FK','Faroe Islands':'FO','Fiji':'FJ','Finland':'FI','France':'FR',";
  js += "'French Guiana':'GF','French Polynesia':'PF','French Southern Territories':'TF',";
  // G
  js += "'Gabon':'GA','Gambia':'GM','Georgia':'GE','Germany':'DE','Ghana':'GH',";
  js += "'Gibraltar':'GI','Greece':'GR','Greenland':'GL','Grenada':'GD','Guadeloupe':'GP','Guam':'GU',";
  js += "'Guatemala':'GT','Guernsey':'GG','Guinea':'GN','Guinea-Bissau':'GW','Guyana':'GY',";
  // H
  js += "'Haiti':'HT','Honduras':'HN','Hong Kong':'HK','Hungary':'HU',";
  // I
  js += "'Iceland':'IS','India':'IN','Indonesia':'ID','Iran':'IR','Iraq':'IQ',";
  js += "'Ireland':'IE','Isle of Man':'IM','Israel':'IL','Italy':'IT','Ivory Coast':'CI',";
  // J
  js += "'Jamaica':'JM','Japan':'JP','Jersey':'JE','Jordan':'JO',";
  // K
  js += "'Kazakhstan':'KZ','Kenya':'KE','Kiribati':'KI','Kosovo':'XK','Kuwait':'KW','Kyrgyzstan':'KG',";
  // L
  js += "'Laos':'LA','Latvia':'LV','Lebanon':'LB','Lesotho':'LS','Liberia':'LR',";
  js += "'Libya':'LY','Liechtenstein':'LI','Lithuania':'LT','Luxembourg':'LU','Luxemburg':'LU',";
  // M
  js += "'Macau':'MO','Macao':'MO','Macedonia':'MK','Madagascar':'MG','Malawi':'MW',";
  js += "'Malaysia':'MY','Maldives':'MV','Mali':'ML',";
  js += "'Malta':'MT','Marshall Islands':'MH','Martinique':'MQ','Mauritania':'MR','Mauretania':'MR',";
  js += "'Mauritius':'MU','Mayotte':'YT','Mexico':'MX','Micronesia':'FM','Moldova':'MD','Monaco':'MC',";
  js += "'Mongolia':'MN','Montserrat':'MS','Montenegro':'ME','Morocco':'MA','Mozambique':'MZ','Myanmar':'MM',";
  // N
  js += "'Namibia':'NA','Nauru':'NR','Nepal':'NP','Netherlands':'NL','New Caledonia':'NC',";
  js += "'New Zealand':'NZ','Nicaragua':'NI','Niger':'NE','Nigeria':'NG','Niue':'NU',";
  js += "'Norfolk Island':'NF','North Korea':'KP','North Macedonia':'MK','Northern Mariana Islands':'MP','Norway':'NO',";
  // O
  js += "'Oman':'OM',";
  // P
  js += "'Pakistan':'PK','Palau':'PW','Palestine':'PS','Panama':'PA','Papua New Guinea':'PG',";
  js += "'Paraguay':'PY','Peru':'PE','Philippines':'PH','Pitcairn Islands':'PN','Poland':'PL','Portugal':'PT',";
  js += "'Puerto Rico':'PR',";
  // Q
  js += "'Qatar':'QA',";
  // R
  js += "'Reunion':'RE','Romania':'RO','Russia':'RU','Rwanda':'RW',";
  // S
  js += "'Saint Barthelemy':'BL','Saint Helena':'SH','Saint Kitts and Nevis':'KN','Saint Kitts And Nevis':'KN','Saint Lucia':'LC',";
  js += "'Saint Martin':'MF','Saint Pierre and Miquelon':'PM','Saint Vincent and the Grenadines':'VC','Saint Vincent And The Grenadines':'VC',";
  js += "'Samoa':'WS','San Marino':'SM','Sao Tome and Principe':'ST','Saudi Arabia':'SA','Senegal':'SN','Serbia':'RS',";
  js += "'Seychelles':'SC','Sierra Leone':'SL','Singapore':'SG','Sint Maarten':'SX','Slovakia':'SK',";
  js += "'Slovenia':'SI','Solomon Islands':'SB','Somalia':'SO','South Africa':'ZA',";
  js += "'South Georgia':'GS','South Korea':'KR','Korea':'KR','Korea Republic Of':'KR','Korea Republic of':'KR','South Sudan':'SS','Spain':'ES','Sri Lanka':'LK',";
  js += "'Sudan':'SD','Suriname':'SR','Svalbard':'SJ','Sweden':'SE','Switzerland':'CH','Syria':'SY',";
  // T
  js += "'Taiwan':'TW','Tajikistan':'TJ','Tanzania':'TZ','Thailand':'TH',";
  js += "'Timor-Leste':'TL','East Timor':'TL','Togo':'TG','Tokelau':'TK','Tonga':'TO',";
  js += "'Trinidad and Tobago':'TT','Trinidad And Tobago':'TT',";
  js += "'Tunisia':'TN','Turkey':'TR','Turkiye':'TR','Turkmenistan':'TM','Turks and Caicos Islands':'TC','Tuvalu':'TV',";
  // U
  js += "'Uganda':'UG','Ukraine':'UA','United Arab Emirates':'AE',";
  js += "'United Kingdom':'GB','United States':'US','United States Virgin Islands':'VI','U.S. Virgin Islands':'VI','Uruguay':'UY','Uzbekistan':'UZ',";
  // V
  js += "'Vanuatu':'VU','Vatican':'VA','Venezuela':'VE','Vietnam':'VN','Virgin Islands':'VI',";
  // W
  js += "'Wallis and Futuna':'WF','Western Sahara':'EH',";
  // Y-Z
  js += "'Yemen':'YE','Zambia':'ZM','Zimbabwe':'ZW'";
  js += "};";
  // Windows (and some Linux desktops) have no colour flag emoji and show the two letters instead. Find out once
  // by drawing a flag on a 1-pixel canvas; if it comes out grey, fetch the Twemoji flags font (78 KB, MIT/CC BY,
  // flags only, cached by the browser) and draw flags with it. Too big for the flash, so it comes from the CDN;
  // without internet the letters stay.
  js += "var flagFont=(function(){try{var c=document.createElement('canvas');c.width=c.height=24;"
        "var x=c.getContext('2d');x.font='20px sans-serif';x.textBaseline='top';"
        "x.fillText(String.fromCodePoint(0x1F1E7,0x1F1F7),0,0);var d=x.getImageData(0,0,24,24).data;"
        "for(var i=0;i<d.length;i+=4)if(d[i+3]>40&&(Math.abs(d[i]-d[i+1])>30||Math.abs(d[i+1]-d[i+2])>30))return false;"
        "var s=document.createElement('style');s.textContent=\"@font-face{font-family:'Flags';unicode-range:U+1F1E6-1F1FF;"
        "src:url(https://cdn.jsdelivr.net/npm/country-flag-emoji-polyfill@0.1.10/dist/TwemojiCountryFlags.woff2) format('woff2');"
        "font-display:swap}.flagf{font-family:'Flags',sans-serif;font-style:normal}\";"
        "document.head.appendChild(s);return true;}catch(e){return false;}})();";
  js += "function countryFlag(name){";
  js += "var iso=countryISO[name];if(!iso)return '\xF0\x9F\x8C\x8D';";
  js += "var f=iso.split('').map(function(c){return String.fromCodePoint(c.charCodeAt(0)+0x1F1A5);}).join('');";
  js += "return flagFont?'<span class=\"flagf\">'+f+'</span>':f;}";
  // "City, State, Country" for a caller: filler words dropped from the end of the state,
  // the state left out when it is the same as the city or the country, or says nothing ("All Regions"); noCountry leaves the country out
  js += "function placeStr(o,noCountry){";
  js += "var c=o.city||'',s=(o.state||'').replace(/ (Region|Province|Prefecture|Oblast|Governorate|District|Voivodeship|Krai|Department)$/,'');if(/^all regions$/i.test(s))s='';";
  js += "var p=[c];var sl=s.toLowerCase();if(s&&sl!==c.toLowerCase()&&sl!==(o.country||'').toLowerCase())p.push(s);if(!noCountry)p.push(o.country||'');";
  js += "return p.filter(Boolean).join(', ');}";
  return js;
}

#endif // WEB_COUNTRY_CODES_H
