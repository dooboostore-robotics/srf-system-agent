import { ResourcesPlugin, type ResourcesHost } from './ResourcesPlugin.ts';

export default { resources: (host: ResourcesHost) => new ResourcesPlugin(host) };
