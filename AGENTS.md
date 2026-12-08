# LED project

## OVERVIEW

Line EDitor (led) is a simple command line utility wrote in C to edit text files using the well known PCRE2 library (Philip Hazel) for modern REGEX syntax and more.
It aims to cover in one tool common text search/replace/process transformations that often need multiple tools combined like sed, grep, tr, awk, perl, xargs ...

## Environement

- test is the directory for test case data
- led implements a static string library that supports UTF-8 the goal is to avoid comple memory management and ensure performance.
- it is possible to make it dynamic in the future?