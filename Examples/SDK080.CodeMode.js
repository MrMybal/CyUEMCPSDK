// Body for cy_tools_execute({code, input:{className?,functionName?}}), executed by the application.
const names = tools.search({category: 'ue_reflection', query: 'describe'});
if (!names.tools.length) return {available: false};
tools.describe('ue_reflection.search');
tools.describe('ue_reflection.describe');
const types = await tools.call('ue_reflection.search', {
    filter: input.className || 'KismetStringLibrary', kind: 'class'
});
if (!types.types.length) return {types: []};
const path = types.types[0].path;
const description = await tools.call('ue_reflection.describe', {
    path, filter: input.functionName || 'Conv_IntToString'
});
return {type: path, functions: description.functions.map(f => ({name: f.name, path: f.path}))};